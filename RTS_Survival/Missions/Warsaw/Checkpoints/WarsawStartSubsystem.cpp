// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawStartSubsystem.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Missions/Warsaw/Checkpoints/WarsawStartAt.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Game/Net/Start/RTSPlayerPause.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace WarsawStartPrivate
{
	constexpr float LookSeconds = 0.25f;

	UWarsawStartSubsystem* Find(const UObject& Context)
	{
		const UGameInstance* const Game = UGameplayStatics::GetGameInstance(&Context);
		return IsValid(Game) ? Game->GetSubsystem<UWarsawStartSubsystem>() : nullptr;
	}

	FName FindOnMap(const AWarsawDirector& Director)
	{
		for (TActorIterator<AWarsawStartAt> It(Director.GetWorld()); It; ++It)
		{
			return It->Checkpoint;
		}
		return NAME_None;
	}
}

void UWarsawStartSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if !UE_BUILD_SHIPPING
	// A core ticker: the world stands still while it waits for the start.
	M_Handle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UWarsawStartSubsystem::PressStart), WarsawStartPrivate::LookSeconds);
#endif
}

void UWarsawStartSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(M_Handle);
	Super::Deinitialize();
}

bool UWarsawStartSubsystem::PressStart(const float Seconds)
{
	const AWarsawDirector* const Director = AWarsawDirector::Get(GetGameInstance()->GetWorld());
	if (not IsValid(Director) || Director->GetIsReady())
	{
		return true;
	}
	const bool bIsScripted = FCString::Strifind(FCommandLine::Get(), TEXT("WarsawScript=")) != nullptr;
	ACPPController* const Player = FRTS_Statics::GetRTSController(Director);
	if (not IsValid(Player) || (not bIsScripted && FindRequest(*Director).IsNone()))
	{
		return true;
	}
	UPlayerStartGameControl* const StartControl = Player->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartControl) && StartControl->GetIsWaitingForPlayerToStart())
	{
		StartControl->PlayerStartedGame();
	}
	if (Player->GetIsGameOnPause())
	{
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

FName UWarsawStartSubsystem::FindRequest(const AWarsawDirector& Director) const
{
	FString Text;
	if (not M_Requested.IsNone())
	{
		return M_Requested;
	}
	if (not bM_HasReadCommandLine && FParse::Value(FCommandLine::Get(), TEXT("WarsawStart="), Text))
	{
		return FName(*Text);
	}
	return WarsawStartPrivate::FindOnMap(Director);
}

const FWarsawCheckpoint* UWarsawStartSubsystem::TakeCheckpoint(const AWarsawDirector& Director)
{
#if UE_BUILD_SHIPPING
	return nullptr;
#else
	UWarsawStartSubsystem* const Start = WarsawStartPrivate::Find(Director);
	if (not IsValid(Start) || not IsValid(Director.GetCheckpoints()))
	{
		return nullptr;
	}
	const FName Name = Start->FindRequest(Director);
	Start->M_Requested = NAME_None;
	Start->bM_HasReadCommandLine = true;
	if (Name.IsNone())
	{
		return nullptr;
	}
	const FWarsawCheckpoint* const Checkpoint = Director.GetCheckpoints()->Find(Name);
	if (not Checkpoint)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Warsaw: no checkpoint %s."), *Name.ToString()));
	}
	return Checkpoint;
#endif
}

int32 UWarsawStartSubsystem::GetSeed(const AWarsawDirector& Director)
{
	int32 Seed = 0;
#if !UE_BUILD_SHIPPING
	if (FParse::Value(FCommandLine::Get(), TEXT("WarsawSeed="), Seed))
	{
		return Seed;
	}
#endif
	return FMath::Rand32();
}

bool UWarsawStartSubsystem::Go(AWarsawDirector& Director, const FName Checkpoint)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	UWarsawStartSubsystem* const Start = WarsawStartPrivate::Find(Director);
	const bool bIsKnown = IsValid(Director.GetCheckpoints()) && Director.GetCheckpoints()->Find(Checkpoint);
	if (not IsValid(Start) || not bIsKnown)
	{
		return false;
	}
	Start->M_Requested = Checkpoint;
	UGameplayStatics::OpenLevel(&Director, FName(*UGameplayStatics::GetCurrentLevelName(&Director)));
	return true;
#endif
}
