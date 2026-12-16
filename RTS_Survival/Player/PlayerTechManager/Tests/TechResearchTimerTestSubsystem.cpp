// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TechResearchTimerTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTechResearchTest, Log, All);

namespace TechResearchTimerTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("TechResearchTimerValidate");
	constexpr float StartDelaySeconds = 5.f;
	// Game seconds to wait for the player's storage (the HQ) before testing without it.
	constexpr float StorageWaitGameSeconds = 60.f;
	constexpr double StartTimeoutRealSeconds = 240.0;
	constexpr double StageTimeoutRealSeconds = 60.0;
	constexpr int32 ExitFrames = 30;

	constexpr int32 ResourceToGrant = 200;
	constexpr int32 WantedCost = 50;
	constexpr int32 UnaffordableCost = 100000000;

	constexpr float FirstResearchSeconds = 2.f;
	constexpr float SecondResearchSeconds = 1.f;
	// The timer steps every 0.1 s of game time; the first step can come up to one frame late.
	constexpr float CompletionSlackSeconds = 0.45f;
	constexpr int32 ExpectedFirstProgressEvents = 20;
	constexpr int32 ProgressEventSlack = 1;
	// Real seconds the game stays paused with a research in progress.
	constexpr double PauseHoldRealSeconds = 1.5;
	// Game seconds the second research runs before the pause.
	constexpr float SecondsBeforePause = 0.35f;
}

bool UTechResearchTimerTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TechResearchTimerTestPrivate::ValidateSwitch);
}

TStatId UTechResearchTimerTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTechResearchTimerTestSubsystem, STATGROUP_Tickables);
}

void UTechResearchTimerTestSubsystem::Tick(const float DeltaTime)
{
	switch (M_Stage)
	{
	case ETechResearchTimerTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case ETechResearchTimerTestStage::FirstResearchRunning:
		TickFirstResearchRunning();
		return;
	case ETechResearchTimerTestStage::PausedResearchHeld:
		TickPausedResearchHeld();
		return;
	case ETechResearchTimerTestStage::PausedResearchRunning:
		TickPausedResearchRunning();
		return;
	case ETechResearchTimerTestStage::ExitPending:
		if (--M_ExitFramesLeft <= 0)
		{
			M_Stage = ETechResearchTimerTestStage::Finished;
			FPlatformMisc::RequestExit(false, TechResearchTimerTestPrivate::ValidateSwitch);
		}
		return;
	case ETechResearchTimerTestStage::Finished:
		return;
	}
}

void UTechResearchTimerTestSubsystem::Check(const bool bCondition, const FString& Description,
                                            const FString& Details)
{
	if (bCondition)
	{
		++M_PassedChecks;
		UE_LOG(LogRTSTechResearchTest, Display, TEXT("RTS_TECH_RESEARCH_TEST CHECK PASS %s %s"), *Description,
		       *Details);
		return;
	}
	++M_FailedChecks;
	UE_LOG(LogRTSTechResearchTest, Error, TEXT("RTS_TECH_RESEARCH_TEST CHECK FAIL %s %s"), *Description, *Details);
}

void UTechResearchTimerTestSubsystem::EnterStage(const ETechResearchTimerTestStage NewStage)
{
	M_Stage = NewStage;
	const UWorld* World = GetWorld();
	M_StageStartGameSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.f;
	M_StageStartRealSeconds = FPlatformTime::Seconds();
}

void UTechResearchTimerTestSubsystem::Finish()
{
	UE_LOG(LogRTSTechResearchTest, Display, TEXT("RTS_TECH_RESEARCH_TEST RESULT %s passed=%d failed=%d"),
	       M_FailedChecks == 0 && M_PassedChecks > 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedChecks, M_FailedChecks);
	M_ExitFramesLeft = TechResearchTimerTestPrivate::ExitFrames;
	M_Stage = ETechResearchTimerTestStage::ExitPending;
}

bool UTechResearchTimerTestSubsystem::StartGameAndGetIsReady() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

ETechnology UTechResearchTimerTestSubsystem::FindUnresearchedTechnology(const UPlayerTechManager& TechManager,
                                                                         const ETechnology StartAfter) const
{
	const UEnum* TechnologyEnum = StaticEnum<ETechnology>();
	if (TechnologyEnum == nullptr)
	{
		return ETechnology::Tech_NONE;
	}
	// The last entry of a UENUM is its hidden _MAX value.
	for (int32 Index = 0; Index < TechnologyEnum->NumEnums() - 1; ++Index)
	{
		const int64 Value = TechnologyEnum->GetValueByIndex(Index);
		if (Value <= static_cast<int64>(StartAfter))
		{
			continue;
		}
		const ETechnology Technology = static_cast<ETechnology>(Value);
		if (not TechManager.HasTechResearched(Technology) && not TechManager.GetIsResearchInProgress(Technology))
		{
			return Technology;
		}
	}
	return ETechnology::Tech_NONE;
}

void UTechResearchTimerTestSubsystem::TickWaitingForStart()
{
	using namespace TechResearchTimerTestPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	if (FPlatformTime::Seconds() - M_StageStartRealSeconds > StartTimeoutRealSeconds && M_StageStartRealSeconds > 0.0)
	{
		Check(false, TEXT("game_started"), TEXT("no running game with a player controller in time"));
		Finish();
		return;
	}
	if (M_StageStartRealSeconds <= 0.0)
	{
		M_StageStartRealSeconds = FPlatformTime::Seconds();
	}
	if (not StartGameAndGetIsReady() || World->GetTimeSeconds() < StartDelaySeconds)
	{
		return;
	}
	// Storage comes with the HQ, which a mission may deploy some seconds into the game; wait for it (bounded by the
	// start timeout above) so the payment checks have something to pay with.
	const UPlayerResourceManager* ResourceManagerToWaitFor = FRTS_Statics::GetPlayerResourceManager(this);
	const bool bCanHoldResources = IsValid(ResourceManagerToWaitFor)
		&& (ResourceManagerToWaitFor->GetResourceStorage(ERTSResourceType::Resource_Radixite) > 0
			|| ResourceManagerToWaitFor->GetResourceStorage(ERTSResourceType::Resource_Metal) > 0);
	if (IsValid(ResourceManagerToWaitFor) && not bCanHoldResources && World->GetTimeSeconds() < StorageWaitGameSeconds)
	{
		return;
	}

	M_TechManager = FRTS_Statics::GetPlayerTechManager(this);
	M_ResourceManager = FRTS_Statics::GetPlayerResourceManager(this);
	const ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	Check(IsValid(M_TechManager) && IsValid(M_ResourceManager), TEXT("managers_found"));
	if (not IsValid(M_TechManager) || not IsValid(M_ResourceManager) || not IsValid(Controller))
	{
		Finish();
		return;
	}
	Check(M_TechManager->GetOwner() == Controller, TEXT("tech_manager_owned_by_local_controller"));
	Check(Controller->GetPlayerResourceManager() == M_ResourceManager,
	      TEXT("resource_manager_is_the_controllers"));

	if (not bM_HasDelegates)
	{
		bM_HasDelegates = true;
		M_TechManager->OnResearchProgress().AddUObject(this, &UTechResearchTimerTestSubsystem::OnResearchProgress);
		M_TechManager->OnResearchCompleted().AddUObject(this, &UTechResearchTimerTestSubsystem::OnResearchCompleted);
	}

	M_FirstTechnology = FindUnresearchedTechnology(*M_TechManager, ETechnology::Tech_NONE);
	M_SecondTechnology = FindUnresearchedTechnology(*M_TechManager, M_FirstTechnology);
	Check(M_FirstTechnology != ETechnology::Tech_NONE && M_SecondTechnology != ETechnology::Tech_NONE,
	      TEXT("two_unresearched_technologies_found"),
	      UEnum::GetValueAsString(M_FirstTechnology) + TEXT(" ") + UEnum::GetValueAsString(M_SecondTechnology));
	if (M_FirstTechnology == ETechnology::Tech_NONE || M_SecondTechnology == ETechnology::Tech_NONE)
	{
		Finish();
		return;
	}

	// Storage caps what can be granted and differs per map: pay with the first resource the player can hold.
	static constexpr ERTSResourceType PayCandidates[] = {
		ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel, ERTSResourceType::Resource_Ammo
	};
	ERTSResourceType PayResource = PayCandidates[0];
	for (const ERTSResourceType Candidate : PayCandidates)
	{
		if (M_ResourceManager->GetResourceStorage(Candidate) <= 0)
		{
			continue;
		}
		(void)M_ResourceManager->AddResource(Candidate, ResourceToGrant);
		if (M_ResourceManager->GetResourceAmount(Candidate) > 0)
		{
			PayResource = Candidate;
			break;
		}
	}
	M_PayResource = PayResource;
	const int32 AmountBefore = M_ResourceManager->GetResourceAmount(PayResource);
	const int32 Cost = FMath::Min(WantedCost, AmountBefore);
	Check(Cost > 0, TEXT("player_holds_resource_to_pay_with"), FString::Printf(TEXT("amount=%d"), AmountBefore));

	TMap<ERTSResourceType, int32> TooExpensive;
	TooExpensive.Add(PayResource, UnaffordableCost);
	const bool bStartedUnaffordable = M_TechManager->TryPayAndStartResearch(
		M_FirstTechnology, TooExpensive, FirstResearchSeconds);
	Check(not bStartedUnaffordable, TEXT("unaffordable_research_refused"));
	Check(M_ResourceManager->GetResourceAmount(PayResource) == AmountBefore, TEXT("unaffordable_research_paid_nothing"));
	Check(not M_TechManager->GetIsResearchInProgress(M_FirstTechnology), TEXT("unaffordable_research_not_running"));

	TMap<ERTSResourceType, int32> Costs;
	if (Cost > 0)
	{
		Costs.Add(PayResource, Cost);
	}
	M_ProgressEventsOfCurrent = 0;
	M_CompletedEventsOfCurrent = 0;
	M_CompletedAtGameSeconds = -1.f;
	const bool bStarted = M_TechManager->TryPayAndStartResearch(M_FirstTechnology, Costs, FirstResearchSeconds);
	Check(bStarted, TEXT("research_started"), UEnum::GetValueAsString(M_FirstTechnology));
	const int32 AmountAfterStart = M_ResourceManager->GetResourceAmount(PayResource);
	Check(AmountAfterStart == AmountBefore - Cost, TEXT("research_paid_once"),
	      FString::Printf(TEXT("before=%d after=%d cost=%d"), AmountBefore, AmountAfterStart, Cost));
	Check(M_TechManager->GetIsResearchInProgress(M_FirstTechnology), TEXT("research_in_progress"));
	Check(not M_TechManager->HasTechResearched(M_FirstTechnology), TEXT("not_researched_at_start"));

	const bool bStartedTwice = M_TechManager->TryPayAndStartResearch(M_FirstTechnology, Costs, FirstResearchSeconds);
	Check(not bStartedTwice, TEXT("second_start_of_running_research_refused"));
	Check(M_ResourceManager->GetResourceAmount(PayResource) == AmountAfterStart,
	      TEXT("second_start_paid_nothing"));

	EnterStage(ETechResearchTimerTestStage::FirstResearchRunning);
}

void UTechResearchTimerTestSubsystem::TickFirstResearchRunning()
{
	using namespace TechResearchTimerTestPrivate;
	if (M_CompletedEventsOfCurrent == 0)
	{
		if (FPlatformTime::Seconds() - M_StageStartRealSeconds > StageTimeoutRealSeconds)
		{
			Check(false, TEXT("first_research_completed"), TEXT("timeout"));
			Finish();
		}
		return;
	}

	const float GameSecondsTaken = M_CompletedAtGameSeconds - M_StageStartGameSeconds;
	Check(GameSecondsTaken >= FirstResearchSeconds - 0.05f
	      && GameSecondsTaken <= FirstResearchSeconds + CompletionSlackSeconds,
	      TEXT("first_research_took_its_time"),
	      FString::Printf(TEXT("took=%.2f wanted=%.2f"), GameSecondsTaken, FirstResearchSeconds));
	Check(FMath::Abs(M_ProgressEventsOfCurrent - ExpectedFirstProgressEvents) <= ProgressEventSlack,
	      TEXT("progress_reported_every_step"),
	      FString::Printf(TEXT("events=%d expected=%d"), M_ProgressEventsOfCurrent, ExpectedFirstProgressEvents));
	Check(M_CompletedEventsOfCurrent == 1, TEXT("completed_reported_once"));
	Check(M_TechManager->HasTechResearched(M_FirstTechnology), TEXT("technology_researched_at_completion"));
	Check(not M_TechManager->GetIsResearchInProgress(M_FirstTechnology), TEXT("no_longer_in_progress"));

	const ERTSResourceType PayResource = M_PayResource;
	const int32 AmountBefore = M_ResourceManager->GetResourceAmount(PayResource);
	TMap<ERTSResourceType, int32> NoCosts;
	Check(not M_TechManager->TryPayAndStartResearch(M_FirstTechnology, NoCosts, FirstResearchSeconds),
	      TEXT("researched_technology_refused"));
	Check(M_ResourceManager->GetResourceAmount(PayResource) == AmountBefore, TEXT("refusal_paid_nothing"));

	M_ProgressEventsOfCurrent = 0;
	M_CompletedEventsOfCurrent = 0;
	M_CompletedAtGameSeconds = -1.f;
	M_LastElapsedReported = 0.f;
	Check(M_TechManager->TryPayAndStartResearch(M_SecondTechnology, NoCosts, SecondResearchSeconds),
	      TEXT("second_research_started"), UEnum::GetValueAsString(M_SecondTechnology));
	EnterStage(ETechResearchTimerTestStage::PausedResearchHeld);
}

void UTechResearchTimerTestSubsystem::TickPausedResearchHeld()
{
	using namespace TechResearchTimerTestPrivate;
	const UWorld* World = GetWorld();
	ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	if (not IsValid(World) || not IsValid(Controller))
	{
		return;
	}
	if (not Controller->GetIsGameOnPause())
	{
		// Let the research run a little, then pause the game with it in progress.
		if (World->GetTimeSeconds() - M_StageStartGameSeconds < SecondsBeforePause)
		{
			return;
		}
		Controller->PauseGame(ERTSPauseGameOptions::ForcePause);
		Check(Controller->GetIsGameOnPause(), TEXT("game_paused_with_research_running"));
		M_ElapsedWhenPaused = M_LastElapsedReported;
		M_StageStartRealSeconds = FPlatformTime::Seconds();
		return;
	}
	if (FPlatformTime::Seconds() - M_StageStartRealSeconds < PauseHoldRealSeconds)
	{
		return;
	}
	Check(M_CompletedEventsOfCurrent == 0 && FMath::IsNearlyEqual(M_LastElapsedReported, M_ElapsedWhenPaused),
	      TEXT("paused_game_holds_research"),
	      FString::Printf(TEXT("elapsed_at_pause=%.2f elapsed_after_hold=%.2f completed=%d"), M_ElapsedWhenPaused,
	                      M_LastElapsedReported, M_CompletedEventsOfCurrent));
	Check(M_TechManager->GetIsResearchInProgress(M_SecondTechnology), TEXT("research_still_in_progress_after_pause"));
	Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	Check(not Controller->GetIsGameOnPause(), TEXT("game_unpaused"));
	EnterStage(ETechResearchTimerTestStage::PausedResearchRunning);
}

void UTechResearchTimerTestSubsystem::TickPausedResearchRunning()
{
	using namespace TechResearchTimerTestPrivate;
	if (M_CompletedEventsOfCurrent == 0)
	{
		if (FPlatformTime::Seconds() - M_StageStartRealSeconds > StageTimeoutRealSeconds)
		{
			Check(false, TEXT("second_research_completed_after_unpause"), TEXT("timeout"));
			Finish();
		}
		return;
	}
	// Whether the technology then counts as researched depends on its effect class loading, which is not the timer's.
	Check(not M_TechManager->GetIsResearchInProgress(M_SecondTechnology),
	      TEXT("second_research_completed_after_unpause"));
	Check(M_CompletedEventsOfCurrent == 1, TEXT("second_completed_reported_once"));
	Finish();
}

void UTechResearchTimerTestSubsystem::OnResearchProgress(const ETechnology Technology,
                                                         const float ElapsedResearchTime, const float ResearchTime)
{
	++M_ProgressEventsOfCurrent;
	M_LastElapsedReported = ElapsedResearchTime;
}

void UTechResearchTimerTestSubsystem::OnResearchCompleted(const ETechnology Technology)
{
	++M_CompletedEventsOfCurrent;
	const UWorld* World = GetWorld();
	M_CompletedAtGameSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.f;
}
