// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CrashSuiteRunner.h"

#if RTS_WITH_CRASH_SUITE

#include "FreedMemoryGuard.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Interfaces/RTSInterface/RTSUnit.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpPawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSCrashSuite, Log, All);

namespace RTSCrashSuite
{
	namespace
	{
		const TCHAR* const Switch = TEXT("RTSCrashSuite");
		// Scenarios that must crash or fail, to prove the suite notices; only run when the filter names them.
		const TCHAR* const SelfTestPrefix = TEXT("SelfTest");
		// The player's start, its interface and the first async searches.
		constexpr double StartDelaySeconds = 3.0;
		// Collections follow a kill closely, when timers and callbacks of the dead unit still run, then thin out.
		constexpr double BusyCollectionSeconds = 1.5;
		constexpr double BusyCollectionInterval = 0.25;
		constexpr double QuietCollectionInterval = 3.0;
		constexpr double CleanUpSeconds = 0.5;
		constexpr float FellOutOfWorldZ = -200000.f;
		constexpr int32 ErrorKeyLength = 160;
		constexpr int32 ErrorsPerRun = 3;
		constexpr int32 ErrorsInSummary = 25;
		// The flat field of RTS_ToCopySmall that the duel and skirmish tests use.
		const FVector FlatFieldCentre(16796.f, -15808.f, 0.f);
		const FVector ArenaNavExtent(3000.f, 3000.f, 50000.f);

		const TCHAR* GetGroupName(const EGroup Group)
		{
			switch (Group)
			{
			case EGroup::Field:
				return TEXT("Field");
			case EGroup::Enemy:
				return TEXT("Enemy");
			case EGroup::Skirmish:
				return TEXT("Skirmish");
			case EGroup::Coop:
				return TEXT("Coop");
			}
			return TEXT("Unknown");
		}

		EGroup GetGroupFromCommandLine()
		{
			FString Name;
			FParse::Value(FCommandLine::Get(), TEXT("-RTSCrashGroup="), Name);
			for (const EGroup Group : {EGroup::Enemy, EGroup::Skirmish, EGroup::Coop})
			{
				if (Name == GetGroupName(Group))
				{
					return Group;
				}
			}
			return EGroup::Field;
		}

		bool GetIsUnit(const AActor& Actor)
		{
			return Actor.IsA<ASquadController>() || Actor.IsA<ASquadUnit>() || Actor.IsA<AHpPawnMaster>()
				|| Actor.IsA<AHPActorObjectsMaster>() || Actor.IsA<ATeamWeapon>() || Actor.Implements<URTSUnit>();
		}

		// What a run may leave behind: units, and the wrecks they turn into, which would block the next run.
		bool GetIsLeftover(const AActor& Actor)
		{
			return GetIsUnit(Actor) || Actor.IsA<ADestructableEnvActor>();
		}
	}

	void FErrorCounter::Serialize(const TCHAR* Message, const ELogVerbosity::Type Verbosity, const FName& Category)
	{
		const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
		if (Message == nullptr || Level == ELogVerbosity::NoLogging || Level > ELogVerbosity::Error)
		{
			return;
		}
		FString Key = Category.ToString() + TEXT(": ") + FString(Message).Left(ErrorKeyLength);
		for (TCHAR& Character : Key)
		{
			if (FChar::IsDigit(Character))
			{
				// Actor numbers and locations would split one problem into many.
				Character = TEXT('#');
			}
			else if (FChar::IsWhitespace(Character))
			{
				Character = TEXT(' ');
			}
		}
		FScopeLock Lock(&M_Lock);
		M_CountByMessage.FindOrAdd(Key)++;
	}

	TArray<TPair<FString, int32>> FErrorCounter::TakeCounts()
	{
		TArray<TPair<FString, int32>> Counts;
		{
			FScopeLock Lock(&M_Lock);
			Counts = M_CountByMessage.Array();
			M_CountByMessage.Reset();
		}
		Counts.Sort([](const TPair<FString, int32>& Left, const TPair<FString, int32>& Right)
		{
			return Left.Value > Right.Value;
		});
		return Counts;
	}

	FRunner::FRunner()
		: M_Errors(MakeUnique<FErrorCounter>()), M_Group(GetGroupFromCommandLine())
	{
		FParse::Value(FCommandLine::Get(), TEXT("-RTSCrashSuite="), M_Filter);
		if (not FParse::Value(FCommandLine::Get(), TEXT("-RTSCrashResults="), M_ResultsPath))
		{
			M_ResultsPath = FPaths::ProjectSavedDir() / TEXT("CrashSuite") / GetGroupName(M_Group) + TEXT(".txt");
		}
		// Each reported error otherwise walks the stack for a dialog, which made the map load six times slower.
		RTSFunctionLibrary::PushModalDialogSuppression();
		CollectRuns();
		M_EndFrameHandle = FCoreDelegates::OnEndFrame.AddRaw(this, &FRunner::OnEndFrame);
		M_EnsureHandle = FCoreDelegates::OnHandleSystemEnsure.AddRaw(this, &FRunner::OnEnsure);
	}

	FRunner::~FRunner()
	{
		FCoreDelegates::OnEndFrame.Remove(M_EndFrameHandle);
		FCoreDelegates::OnHandleSystemEnsure.Remove(M_EnsureHandle);
	}

	void FRunner::OnEnsure()
	{
		++M_Ensures;
	}

	void FRunner::CollectRuns()
	{
		const bool bFull = FParse::Param(FCommandLine::Get(), TEXT("RTSCrashFull"));
		// A large group can be split over processes; whole scenarios, so each process loads their assets once.
		int32 Shard = 0;
		int32 ShardCount = 1;
		FParse::Value(FCommandLine::Get(), TEXT("-RTSCrashShard="), Shard);
		FParse::Value(FCommandLine::Get(), TEXT("-RTSCrashShardCount="), ShardCount);
		int32 ScenarioIndex = 0;
		TArray<FRegisteredScenario>& Scenarios = GetRegisteredScenarios();
		Scenarios.Sort([](const FRegisteredScenario& Left, const FRegisteredScenario& Right)
		{
			return Left.Name < Right.Name;
		});
		for (const FRegisteredScenario& Scenario : Scenarios)
		{
			if (Scenario.Group == M_Group && ScenarioIndex++ % FMath::Max(ShardCount, 1) == Shard)
			{
				AddRunsOf(Scenario, bFull);
			}
		}
		SkipRunsOfEarlierProcess();
	}

	void FRunner::AddRunsOf(const FRegisteredScenario& Scenario, const bool bFull)
	{
		TArray<FKillVariant> Variants;
		Variants.Add({NoKillPhase, EVictims::One, EDeath::Destroy});
		for (const FString& Phase : Scenario.KillPhases)
		{
			// The two that differ most always run; the full suite adds the other combinations.
			Variants.Add({Phase, EVictims::All, EDeath::Destroy});
			Variants.Add({Phase, EVictims::One, EDeath::Damage});
			if (bFull)
			{
				Variants.Add({Phase, EVictims::One, EDeath::Destroy});
				Variants.Add({Phase, EVictims::All, EDeath::Damage});
			}
		}
		for (const FKillVariant& Variant : Variants)
		{
			FRun Run;
			Run.Scenario = &Scenario;
			Run.Kill = Variant;
			Run.Id = Scenario.Name + TEXT("/") + Variant.ToString();
			const bool bIsSelfTest = Run.Id.StartsWith(SelfTestPrefix);
			const bool bIsWanted = M_Filter.IsEmpty() ? not bIsSelfTest
				: Run.Id.Contains(M_Filter) && (not bIsSelfTest || M_Filter.StartsWith(SelfTestPrefix));
			if (bIsWanted)
			{
				M_Runs.Add(Run);
			}
		}
	}

	void FRunner::SkipRunsOfEarlierProcess()
	{
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *M_ResultsPath);
		TSet<FString> Begun;
		for (const FString& Line : Lines)
		{
			TArray<FString> Fields;
			Line.ParseIntoArray(Fields, TEXT("\t"));
			if (Fields.Num() > 1 && Fields[0] == TEXT("BEGIN"))
			{
				Begun.Add(Fields[1]);
			}
		}
		M_Runs.RemoveAll([&Begun](const FRun& Run) { return Begun.Contains(Run.Id); });
	}

	void FRunner::WriteLine(const FString& Line) const
	{
		FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *M_ResultsPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		                              &IFileManager::Get(), FILEWRITE_Append);
		UE_LOG(LogRTSCrashSuite, Display, TEXT("RTS_CRASH_SUITE %s"), *Line);
	}

	bool FRunner::GetIsGameReady(UWorld*& OutWorld) const
	{
		OutWorld = nullptr;
		if (GEngine == nullptr)
		{
			return false;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (Context.WorldType == EWorldType::Game && IsValid(World) && World->HasBegunPlay())
			{
				OutWorld = World;
			}
		}
		return OutWorld != nullptr && IsValid(Cast<ACPPController>(OutWorld->GetFirstPlayerController()));
	}

	void FRunner::KeepGameRunning(ACPPController& Player) const
	{
		UPlayerStartGameControl* StartGameControl = Player.FindComponentByClass<UPlayerStartGameControl>();
		if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
		{
			StartGameControl->PlayerStartedGame();
		}
		if (Player.GetIsGameOnPause())
		{
			Player.PauseAndLockGame(false);
			Player.PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}

	void FRunner::ChooseArena(UWorld& World)
	{
		FVector Candidate = FlatFieldCentre;
		const APlayerController* Player = World.GetFirstPlayerController();
		if (M_Group == EGroup::Enemy && IsValid(Player) && IsValid(Player->GetPawn()))
		{
			Candidate = Player->GetPawn()->GetActorLocation();
		}
		const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(&World);
		FNavLocation OnNavmesh;
		const bool bIsOnNavmesh = IsValid(Navigation)
			&& Navigation->ProjectPointToNavigation(Candidate, OnNavmesh, ArenaNavExtent);
		M_Arena = bIsOnNavmesh ? OnNavmesh.Location : Candidate;
		WriteLine(FString::Printf(TEXT("INFO\tarena %s on_navmesh=%d runs=%d"), *M_Arena.ToCompactString(), bIsOnNavmesh ? 1 : 0,
		                          M_Runs.Num()));
	}

	void FRunner::ClearMap(UWorld& World) const
	{
		TArray<TWeakObjectPtr<AActor>> MapUnits;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (GetIsUnit(**It))
			{
				MapUnits.Add(*It);
			}
		}
		for (const TWeakObjectPtr<AActor>& Unit : MapUnits)
		{
			// A squad takes its soldiers along.
			if (Unit.IsValid())
			{
				Unit->Destroy();
			}
		}
		FFreedMemoryGuard::CollectGarbageGuarded();
		WriteLine(FString::Printf(TEXT("INFO\tremoved %d units of the map"), MapUnits.Num()));
	}

	void FRunner::OnEndFrame()
	{
		UWorld* World = nullptr;
		if (M_State == EState::Finished || not GetIsGameReady(World))
		{
			return;
		}
		if (M_World != World)
		{
			M_World = World;
			M_StateStart = World->GetTimeSeconds();
		}
		++M_Frames;
		KeepGameRunning(*CastChecked<ACPPController>(World->GetFirstPlayerController()));
		switch (M_State)
		{
		case EState::WaitingForGame:
			if (World->GetTimeSeconds() - M_StateStart < StartDelaySeconds)
			{
				return;
			}
			FFreedMemoryGuard::Install();
			GLog->AddOutputDevice(M_Errors.Get());
			M_SuiteStartReal = FPlatformTime::Seconds();
			ChooseArena(*World);
			ClearMap(*World);
			BeginNextRun(*World);
			return;
		case EState::Running:
			TickSteps(*World);
			return;
		case EState::CleaningUp:
			TickCleanUp(*World);
			return;
		case EState::Finished:
			return;
		}
	}

	void FRunner::BeginNextRun(UWorld& World)
	{
		++M_RunIndex;
		if (not M_Runs.IsValidIndex(M_RunIndex))
		{
			Finish();
			return;
		}
		const FRun& Run = M_Runs[M_RunIndex];
		WriteLine(TEXT("BEGIN\t") + Run.Id);
		GLog->Flush();
		(void)M_Errors->TakeCounts();
		M_Ensures = 0;
		M_Collections = 0;
		M_Frames = 0;
		M_CollectionSeconds = 0.0;
		M_StepIndex = 0;
		M_LastKill = -1.0;
		M_LastCollection = World.GetTimeSeconds();
		M_StepStart = World.GetTimeSeconds();
		M_RunStartReal = FPlatformTime::Seconds();
		if (M_RunIndex == 0)
		{
			// Only once: a unit that arrives late, between two runs, must not pass for one that belongs here.
			RememberUnits(World);
		}
		M_Scenario = MakeUnique<FScenario>(World, Run.Kill, M_Arena);
		Run.Scenario->Build(*M_Scenario);
		M_State = EState::Running;
	}

	void FRunner::TickSteps(UWorld& World)
	{
		TickGarbageCollection(World);
		const double Now = World.GetTimeSeconds();
		while (M_Scenario->M_Steps.IsValidIndex(M_StepIndex))
		{
			const bool bKilledBefore = M_Scenario->bM_HasKilled;
			if (not RunStep(M_Scenario->M_Steps[M_StepIndex], static_cast<float>(Now - M_StepStart)))
			{
				return;
			}
			++M_StepIndex;
			M_StepStart = Now;
			if (M_Scenario->bM_HasKilled && not bKilledBefore)
			{
				// The game gets a frame with the units gone before the next step.
				M_LastKill = Now;
				return;
			}
		}
		BeginCleanUp(World);
	}

	bool FRunner::RunStep(FScenario::FStep& Step, const float SecondsInStep)
	{
		switch (Step.Type)
		{
		case FScenario::FStep::EType::Do:
			Step.Action();
			return true;
		case FScenario::FStep::EType::Wait:
			return SecondsInStep >= Step.Seconds;
		case FScenario::FStep::EType::WaitUntil:
			if (Step.Condition())
			{
				(void)M_Scenario->Check(true, Step.Label);
				return true;
			}
			if (SecondsInStep < Step.Seconds)
			{
				return false;
			}
			// After a kill the event may rightly never complete; only the run without one must reach it.
			if (not M_Scenario->bM_HasKilled)
			{
				(void)M_Scenario->Check(false, TEXT("reached:") + Step.Label);
			}
			return true;
		case FScenario::FStep::EType::KillPoint:
			MakeKill(Step);
			return true;
		case FScenario::FStep::EType::StopIfKilled:
			if (M_Scenario->bM_HasKilled)
			{
				M_StepIndex = M_Scenario->M_Steps.Num();
			}
			return true;
		}
		return true;
	}

	void FRunner::MakeKill(const FScenario::FStep& Step)
	{
		if (Step.Label != M_Scenario->M_Kill.Phase)
		{
			return;
		}
		TArray<AActor*> Victims = Step.GetVictims();
		Victims.RemoveAll([](const AActor* Victim) { return not IsValid(Victim); });
		if (not M_Scenario->Check(not Victims.IsEmpty(), TEXT("has_victims:") + Step.Label))
		{
			return;
		}
		if (M_Scenario->M_Kill.Victims == EVictims::One)
		{
			Victims.SetNum(1);
		}
		// Killing one victim can destroy the next, so they are held weakly.
		TArray<TWeakObjectPtr<AActor>> WeakVictims(Victims);
		for (const TWeakObjectPtr<AActor>& Victim : WeakVictims)
		{
			M_Scenario->Kill(Victim.Get(), M_Scenario->M_Kill.Death);
		}
		M_Scenario->CollectGarbageNow();
	}

	void FRunner::TickGarbageCollection(UWorld& World)
	{
		const double Now = World.GetTimeSeconds();
		const bool bIsBusy = M_LastKill >= 0.0 && Now - M_LastKill < BusyCollectionSeconds;
		if (Now - M_LastCollection < (bIsBusy ? BusyCollectionInterval : QuietCollectionInterval))
		{
			return;
		}
		M_LastCollection = Now;
		const double Start = FPlatformTime::Seconds();
		FFreedMemoryGuard::CollectGarbageGuarded();
		M_CollectionSeconds += FPlatformTime::Seconds() - Start;
		++M_Collections;
	}

	void FRunner::RememberUnits(UWorld& World)
	{
		M_UnitsBeforeRun.Reset();
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (GetIsLeftover(**It))
			{
				M_UnitsBeforeRun.Add(*It);
			}
		}
	}

	void FRunner::DestroyUnitsOfRun(UWorld& World) const
	{
		TArray<TWeakObjectPtr<AActor>> Doomed = M_Scenario->M_Tracked;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (GetIsLeftover(**It) && not M_UnitsBeforeRun.Contains(*It))
			{
				Doomed.Add(*It);
			}
		}
		for (const TWeakObjectPtr<AActor>& Unit : Doomed)
		{
			if (Unit.IsValid())
			{
				Unit->Destroy();
			}
		}
	}

	void FRunner::CheckUnits(UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (not GetIsUnit(**It))
			{
				continue;
			}
			const FVector Location = It->GetActorLocation();
			if (Location.ContainsNaN() || Location.Z < FellOutOfWorldZ)
			{
				(void)M_Scenario->Check(false, TEXT("unit_on_the_map:") + It->GetClass()->GetName());
			}
		}
	}

	TArray<FString> FRunner::GetVictimsStillInMemory() const
	{
		TArray<FString> Names;
		for (int32 Index = 0; Index < M_Scenario->M_Victims.Num(); ++Index)
		{
			// Also true for a destroyed actor that something still references.
			if (M_Scenario->M_Victims[Index].Get(true) != nullptr)
			{
				Names.Add(M_Scenario->M_VictimNames[Index]);
			}
		}
		return Names;
	}

	void FRunner::BeginCleanUp(UWorld& World)
	{
		// A run that was killed halfway may have left the game sped up.
		World.GetWorldSettings()->SetTimeDilation(1.f);
		CheckUnits(World);
		DestroyUnitsOfRun(World);
		FFreedMemoryGuard::CollectGarbageGuarded();
		M_StateStart = World.GetTimeSeconds();
		M_State = EState::CleaningUp;
	}

	void FRunner::TickCleanUp(UWorld& World)
	{
		if (World.GetTimeSeconds() - M_StateStart < CleanUpSeconds)
		{
			return;
		}
		// Units that were still loading or packed in a transport arrive late.
		DestroyUnitsOfRun(World);
		FFreedMemoryGuard::CollectGarbageGuarded();
		EndRun();
		BeginNextRun(World);
	}

	void FRunner::EndRun()
	{
		const FRun& Run = M_Runs[M_RunIndex];
		(void)M_Scenario->Check(M_Ensures == 0, TEXT("no_ensure"));
		if (Run.Kill.Phase != NoKillPhase)
		{
			(void)M_Scenario->Check(M_Scenario->bM_HasKilled, TEXT("kill_point_reached:") + Run.Kill.Phase);
		}
		const TArray<TPair<FString, int32>> Errors = M_Errors->TakeCounts();
		int32 ErrorCount = 0;
		TArray<FString> TopErrors;
		for (const TPair<FString, int32>& Error : Errors)
		{
			ErrorCount += Error.Value;
			M_ErrorTotals.FindOrAdd(Error.Key) += Error.Value;
			if (TopErrors.Num() < ErrorsPerRun)
			{
				TopErrors.Add(FString::Printf(TEXT("%dx %s"), Error.Value, *Error.Key));
			}
		}
		const TArray<FString> Held = GetVictimsStillInMemory();
		const bool bPassed = M_Scenario->M_FailedChecks.IsEmpty();
		bPassed ? ++M_Passed : ++M_Failed;
		WriteLine(FString::Printf(TEXT("END\t%s\t%s\tms=%.0f frames=%d gc=%d gc_ms=%.0f checks=%d victims=%d held=%d errors=%d\t%s\t%s\t%s"),
		                          *Run.Id, bPassed ? TEXT("PASS") : TEXT("FAIL"),
		                          (FPlatformTime::Seconds() - M_RunStartReal) * 1000.0, M_Frames, M_Collections,
		                          M_CollectionSeconds * 1000.0, M_Scenario->M_ChecksPassed, M_Scenario->M_Victims.Num(),
		                          Held.Num(), ErrorCount,
		                          *(TEXT("failed=") + FString::Join(M_Scenario->M_FailedChecks, TEXT(";"))),
		                          *(TEXT("held=") + FString::Join(Held, TEXT(";"))),
		                          *(TEXT("errors=") + FString::Join(TopErrors, TEXT(" | ")))));
		M_Scenario.Reset();
	}

	void FRunner::Finish()
	{
		M_State = EState::Finished;
		GLog->RemoveOutputDevice(M_Errors.Get());
		M_ErrorTotals.ValueSort([](const int32 Left, const int32 Right) { return Left > Right; });
		int32 Printed = 0;
		for (const TPair<FString, int32>& Error : M_ErrorTotals)
		{
			if (++Printed > ErrorsInSummary)
			{
				break;
			}
			WriteLine(FString::Printf(TEXT("ERROR\t%d\t%s"), Error.Value, *Error.Key));
		}
		WriteLine(FString::Printf(TEXT("DONE\tpassed=%d failed=%d seconds=%.1f"), M_Passed, M_Failed,
		                          FPlatformTime::Seconds() - M_SuiteStartReal));
		FFreedMemoryGuard::Uninstall();
		GLog->Flush();
		// Forced: the ordinary shutdown of an editor build takes seconds and tests nothing of the game.
		FPlatformMisc::RequestExitWithStatus(true, M_Failed == 0 ? 0 : 1);
	}

	namespace
	{
		TUniquePtr<FRunner> GRunner;

		/** Made with the first game world: before its map loads, and after every scenario has registered itself. */
		struct FStarter
		{
			FStarter()
			{
				FWorldDelegates::OnPostWorldInitialization.AddStatic(&FStarter::HandleWorld);
			}

			static void HandleWorld(UWorld* World, const UWorld::InitializationValues)
			{
				FString Filter;
				const bool bIsRequested = FParse::Param(FCommandLine::Get(), Switch)
					|| FParse::Value(FCommandLine::Get(), TEXT("-RTSCrashSuite="), Filter);
				if (bIsRequested && not GRunner.IsValid() && IsValid(World) && World->IsGameWorld())
				{
					GRunner = MakeUnique<FRunner>();
				}
			}
		};

		FStarter GStarter;
	}
}

#endif // RTS_WITH_CRASH_SUITE
