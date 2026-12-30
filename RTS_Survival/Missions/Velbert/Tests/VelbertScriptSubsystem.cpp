// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertScriptSubsystem.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Missions/Velbert/Checkpoints/VelbertDeveloper.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPlayerPart.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertScriptPrivate
{
	constexpr float StepSeconds = 0.25f;
	constexpr float GiveUpSeconds = 240.f;
	constexpr double SettleSeconds = 1.0;

	bool GetIsNavigationBuilding(const UWorld& World)
	{
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		return IsValid(Navigation) && Navigation->GetNumRemainingBuildTasks() > 0;
	}

	bool TryReadScript(FString& OutScript)
	{
		constexpr bool bStopsAtComma = false;
		return FParse::Value(FCommandLine::Get(), TEXT("VelbertScript="), OutScript, bStopsAtComma);
	}
}

bool UVelbertScriptSubsystem::ShouldCreateSubsystem(UObject* const Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	FString Script;
	return Super::ShouldCreateSubsystem(Outer) && VelbertScriptPrivate::TryReadScript(Script);
#endif
}

void UVelbertScriptSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FString Script;
	(void)VelbertScriptPrivate::TryReadScript(Script);
	constexpr bool bCullEmpty = true;
	(void)Script.ParseIntoArray(M_Commands, TEXT(";"), bCullEmpty);
	M_Handle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UVelbertScriptSubsystem::Tick), VelbertScriptPrivate::StepSeconds);
}

void UVelbertScriptSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(M_Handle);
	Super::Deinitialize();
}

bool UVelbertScriptSubsystem::GetIsStuck(const float Seconds, const bool bIsReady)
{
	M_SecondsWithoutMission = bIsReady ? 0.f : M_SecondsWithoutMission + Seconds;
	return M_SecondsWithoutMission > VelbertScriptPrivate::GiveUpSeconds;
}

bool UVelbertScriptSubsystem::Tick(const float Seconds)
{
	const UWorld* const World = GetGameInstance()->GetWorld();
	AVelbertDirector* const Director = AVelbertDirector::Get(World);
	const bool bIsReady = IsValid(Director) && Director != M_Left.Get() && Director->GetIsReady()
		&& (Director == M_Started.Get() || not VelbertUnits::GetIsGroundUnfinished(*Director));
	// The ticker hands over the time of one frame, not the time since its last call.
	if (GetIsStuck(VelbertScriptPrivate::StepSeconds, bIsReady))
	{
		UE_LOG(LogVelbert, Error, TEXT("RTS_VELBERT script FAILED: no mission started"));
		FPlatformMisc::RequestExit(false);
		return false;
	}
	if (not bIsReady)
	{
		M_NextAt = -1.0;
		return true;
	}
	if (M_NextAt < 0.0)
	{
		// From now on vehicles that change the ground must not shorten a wait.
		M_Started = Director;
		M_NextAt = World->GetTimeSeconds() + VelbertScriptPrivate::SettleSeconds;
	}
	M_TurnMeter.Step(*World);
	StepLamp(*Director);
	if (World->IsPaused())
	{
		// The result screen stops the world; the script goes on.
		M_NextAt -= VelbertScriptPrivate::StepSeconds;
	}
	if (World->GetTimeSeconds() >= M_NextAt)
	{
		RunNext(*Director);
	}
	return true;
}

void UVelbertScriptSubsystem::WaitForState(AVelbertDirector& Director, const TArray<FString>& Words)
{
	constexpr int32 StateEvery = 30;
	Director.CutFilm();
	const int32 Left = FCString::Atoi(*Words[2]);
	const FString State = VelbertDeveloper::Describe(Director);
	const bool bIsThere = State.Contains(Words[1]);
	if (bIsThere || Left <= 0)
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT script [Until %s] reached=%d left=%d %s"), *Words[1], bIsThere, Left, *State);
		return;
	}
	UE_CLOG(Left % StateEvery == 0, LogVelbert, Display, TEXT("RTS_VELBERT script [State] %s"), *State);
	M_Commands.Insert(FString::Printf(TEXT("Until %s %d"), *Words[1], Left - 1), 0);
	M_NextAt = Director.GetWorld()->GetTimeSeconds() + 1.0;
}

void UVelbertScriptSubsystem::LeaveOutWhenPast(AVelbertDirector& Director, const TArray<FString>& Words)
{
	if (not VelbertDeveloper::Describe(Director).Contains(Words[1]))
	{
		return;
	}
	const int32 Count = FMath::Clamp(FCString::Atoi(*Words[2]), 0, M_Commands.Num());
	M_Commands.RemoveAt(0, Count);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT script [Past %s] left_out=%d"), *Words[1], Count);
}

void UVelbertScriptSubsystem::WaitForRadixite(const AVelbertDirector& Director, const TArray<FString>& Words)
{
	const UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(&Director);
	const int32 Stock = IsValid(Resources) ? Resources->GetResourceAmount(ERTSResourceType::Resource_Radixite) : 0;
	const int32 Left = FCString::Atoi(*Words[2]);
	if (Stock < FCString::Atoi(*Words[1]) && Left > 0)
	{
		M_Commands.Insert(FString::Printf(TEXT("Save %s %d"), *Words[1], Left - 1), 0);
		M_NextAt = Director.GetWorld()->GetTimeSeconds() + 1.0;
		return;
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT script [Save %s] radixite=%d left=%d"), *Words[1], Stock, Left);
}

void UVelbertScriptSubsystem::StepLamp(AVelbertDirector& Director)
{
	// Longer than the switch itself takes.
	constexpr double SecondsBetweenPresses = 8.0;
	const FVelbertState& State = Director.GetState();
	const double Now = Director.GetWorld()->GetTimeSeconds();
	if (M_LampLead <= 0.f || Now < M_NextLampAt || Director.GetWorld()->IsPaused())
	{
		return;
	}
	const float ToFlight = Director.GetRules().GetSecondsToFlight();
	// From the announcement until it has left, the column counts every light it passes.
	const bool bHasColumn = State.Stage == EVelbertStageId::GoHome;
	const bool bWantsDark = bHasColumn || State.Flight.bIsFlying || (ToFlight >= 0.f && ToFlight <= M_LampLead);
	if (bWantsDark == State.bIsDark)
	{
		return;
	}
	M_NextLampAt = Now + SecondsBetweenPresses;
	(void)VelbertDeveloper::Run(Director, {TEXT("Press"), TEXT("blackout")});
}

void UVelbertScriptSubsystem::WaitForUnits(const AVelbertDirector& Director, const int32 Left)
{
	const int32 Own = Director.GetPlayerPart()->GetForceComing();
	const int32 Guns = Director.GetGuns()->CountComingGuns();
	if (Own + Guns > 0 && Left > 0)
	{
		M_Commands.Insert(FString::Printf(TEXT("Force %d"), Left - 1), 0);
		M_NextAt = Director.GetWorld()->GetTimeSeconds() + 1.0;
		return;
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT script [Force] still_loading own=%d howitzers=%d left=%d"), Own, Guns, Left);
}

void UVelbertScriptSubsystem::RunNext(AVelbertDirector& Director)
{
	if (M_Commands.IsEmpty())
	{
		return;
	}
	const FString Command = M_Commands[0].TrimStartAndEnd();
	M_Commands.RemoveAt(0);
	TArray<FString> Words;
	(void)Command.ParseIntoArrayWS(Words);
	if (Words.IsEmpty())
	{
		return;
	}
	if (Words[0] == TEXT("Wait"))
	{
		M_NextAt = Director.GetWorld()->GetTimeSeconds() + (Words.IsValidIndex(1) ? FCString::Atod(*Words[1]) : 1.0);
		return;
	}
	if (Words[0] == TEXT("Until") && Words.IsValidIndex(2))
	{
		WaitForState(Director, Words);
		return;
	}
	if (Words[0] == TEXT("Past") && Words.IsValidIndex(2))
	{
		LeaveOutWhenPast(Director, Words);
		return;
	}
	if (Words[0] == TEXT("Save") && Words.IsValidIndex(2))
	{
		WaitForRadixite(Director, Words);
		return;
	}
	if (Words[0] == TEXT("Lamp") && Words.IsValidIndex(1))
	{
		M_LampLead = FCString::Atof(*Words[1]);
		return;
	}
	if (Words[0] == TEXT("Ground"))
	{
		// Asks again every second while the navigation builds, as often as the number says.
		const int32 Tries = Words.IsValidIndex(1) ? FCString::Atoi(*Words[1]) : 0;
		const bool bIsBuilding = VelbertScriptPrivate::GetIsNavigationBuilding(*Director.GetWorld());
		if (bIsBuilding && Tries > 0)
		{
			M_Commands.Insert(FString::Printf(TEXT("Ground %d"), Tries - 1), 0);
			M_NextAt = Director.GetWorld()->GetTimeSeconds() + 1.0;
			return;
		}
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT script [Ground] building=%d tries_left=%d"), bIsBuilding, Tries);
		return;
	}
	if (Words[0] == TEXT("Force"))
	{
		WaitForUnits(Director, Words.IsValidIndex(1) ? FCString::Atoi(*Words[1]) : 0);
		return;
	}
	if (Words[0] == TEXT("Turns"))
	{
		M_TurnMeter.Report();
		return;
	}
	if (Words[0] == TEXT("Nav"))
	{
		// What the navigation still has to do; -ini:Engine:[Core.Log]:LogNavigationDirtyArea=VeryVerbose names who asked for it.
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Director.GetWorld());
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT script [Nav] t=%.0f open=%d running=%d dirty=%d"), Director.GetWorld()->GetTimeSeconds(),
		       IsValid(Navigation) ? Navigation->GetNumRemainingBuildTasks() : -1, IsValid(Navigation) ? Navigation->GetNumRunningBuildTasks() : -1,
		       IsValid(Navigation) ? Navigation->GetNumDirtyAreas() : -1);
		return;
	}
	if (Words[0] == TEXT("Quit"))
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT script finished"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	if (Words[0] == TEXT("Exec"))
	{
		// Any console command of the engine, for example: Exec scalability 3
		(void)GEngine->Exec(Director.GetWorld(), *Command.Mid(Words[0].Len()).TrimStart());
		return;
	}
	if (Words[0] == TEXT("Shot") && Words.IsValidIndex(1))
	{
		constexpr bool bShowUI = true;
		constexpr bool bAddSuffix = false;
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(
			FPaths::ProjectSavedDir() / TEXT("Velbert/shots") / Words[1] + TEXT(".png")), bShowUI, bAddSuffix);
		return;
	}
	if (Words[0] == TEXT("Go"))
	{
		M_Left = &Director;
		M_NextAt = -1.0;
	}
	const FString Answer = VelbertDeveloper::Run(Director, Words);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT script [%s] %s"), *Command, *Answer);
}
