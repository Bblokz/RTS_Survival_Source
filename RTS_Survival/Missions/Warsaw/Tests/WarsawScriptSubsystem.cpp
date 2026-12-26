// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawScriptSubsystem.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Missions/Warsaw/Checkpoints/WarsawDeveloper.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawMapPicture.h"

namespace WarsawScriptPrivate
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
		return FParse::Value(FCommandLine::Get(), TEXT("WarsawScript="), OutScript, bStopsAtComma);
	}
}

bool UWarsawScriptSubsystem::ShouldCreateSubsystem(UObject* const Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	FString Script;
	return Super::ShouldCreateSubsystem(Outer) && WarsawScriptPrivate::TryReadScript(Script);
#endif
}

void UWarsawScriptSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FString Script;
	(void)WarsawScriptPrivate::TryReadScript(Script);
	constexpr bool bCullEmpty = true;
	(void)Script.ParseIntoArray(M_Commands, TEXT(";"), bCullEmpty);
	M_Handle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UWarsawScriptSubsystem::Tick), WarsawScriptPrivate::StepSeconds);
	WarsawMapPicture::Start(*GetGameInstance());
}

void UWarsawScriptSubsystem::Deinitialize()
{
	WarsawMapPicture::Stop();
	FTSTicker::GetCoreTicker().RemoveTicker(M_Handle);
	Super::Deinitialize();
}

bool UWarsawScriptSubsystem::GetIsStuck(const float Seconds, const bool bIsReady)
{
	M_SecondsWithoutMission = bIsReady ? 0.f : M_SecondsWithoutMission + Seconds;
	// UWarsawCampaignTestSubsystem passes the menus first and has its own limit.
	FString Doctrine;
	const bool bIsCampaign = FParse::Value(FCommandLine::Get(), TEXT("WarsawCampaign="), Doctrine);
	return not bIsCampaign && M_SecondsWithoutMission > WarsawScriptPrivate::GiveUpSeconds;
}

bool UWarsawScriptSubsystem::Tick(const float Seconds)
{
	const UWorld* const World = GetGameInstance()->GetWorld();
	AWarsawDirector* const Director = AWarsawDirector::Get(World);
	const bool bIsReady = IsValid(Director) && Director != M_Left.Get() && Director->GetIsReady()
		&& not WarsawUnits::GetIsGroundUnfinished(*Director);
	// The ticker hands over the time of one frame, not the time since its last call.
	if (GetIsStuck(WarsawScriptPrivate::StepSeconds, bIsReady))
	{
		UE_LOG(LogWarsaw, Error, TEXT("RTS_WARSAW script FAILED: no mission started"));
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
		M_NextAt = World->GetTimeSeconds() + WarsawScriptPrivate::SettleSeconds;
	}
	if (World->IsPaused())
	{
		// The result screen stops the world; the script goes on.
		M_NextAt -= WarsawScriptPrivate::StepSeconds;
	}
	M_Battle.Step(*Director);
	M_Attacker.Step(*Director);
	if (M_Salvo.GetIsRunning())
	{
		// The next command comes after the last trial.
		M_Salvo.Step(*Director);
		return true;
	}
	if (World->GetTimeSeconds() >= M_NextAt)
	{
		RunNext(*Director);
	}
	return true;
}

void UWarsawScriptSubsystem::RunNext(AWarsawDirector& Director)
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
	if (Words[0] == TEXT("Ground"))
	{
		// Asks again every second while the navigation builds, as often as the number says.
		const int32 Tries = Words.IsValidIndex(1) ? FCString::Atoi(*Words[1]) : 0;
		const bool bIsBuilding = WarsawScriptPrivate::GetIsNavigationBuilding(*Director.GetWorld());
		if (bIsBuilding && Tries > 0)
		{
			M_Commands.Insert(FString::Printf(TEXT("Ground %d"), Tries - 1), 0);
			M_NextAt = Director.GetWorld()->GetTimeSeconds() + 1.0;
			return;
		}
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW script [Ground] building=%d tries_left=%d"), bIsBuilding, Tries);
		return;
	}
	if (Words[0] == TEXT("Record"))
	{
		M_Battle.Start();
		return;
	}
	if (Words[0] == TEXT("Fight"))
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW script [%s] %s"), *Command, *M_Attacker.Start(Director, Words));
		return;
	}
	if (Words[0] == TEXT("Join"))
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW script [Join] %s"), *M_Attacker.Join(Director));
		return;
	}
	if (Words[0] == TEXT("Salvo"))
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW script [%s] %s"), *Command, *M_Salvo.Start(Director, Words));
		return;
	}
	if (Words[0] == TEXT("Nav"))
	{
		// What the navigation still has to do; -ini:Engine:[Core.Log]:LogNavigationDirtyArea=VeryVerbose names who asked for it.
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Director.GetWorld());
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW script [Nav] t=%.0f open=%d running=%d dirty=%d"), Director.GetWorld()->GetTimeSeconds(),
		       IsValid(Navigation) ? Navigation->GetNumRemainingBuildTasks() : -1, IsValid(Navigation) ? Navigation->GetNumRunningBuildTasks() : -1,
		       IsValid(Navigation) ? Navigation->GetNumDirtyAreas() : -1);
		return;
	}
	if (Words[0] == TEXT("Quit"))
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW script finished"));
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
			FPaths::ProjectSavedDir() / TEXT("Warsaw/mission/shots") / Words[1] + TEXT(".png")), bShowUI, bAddSuffix);
		return;
	}
	if (Words[0] == TEXT("Go"))
	{
		M_Left = &Director;
		M_NextAt = -1.0;
	}
	const FString Answer = WarsawDeveloper::Run(Director, Words);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW script [%s] %s"), *Command, *Answer);
}
