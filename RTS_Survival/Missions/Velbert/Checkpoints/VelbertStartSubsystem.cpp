// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertStartSubsystem.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Missions/Velbert/Checkpoints/VelbertStartAt.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Game/Net/Start/RTSPlayerPause.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertStartPrivate
{
	constexpr float LookSeconds = 0.25f;

	UVelbertStartSubsystem* Find(const UObject& Context)
	{
		const UGameInstance* const Game = UGameplayStatics::GetGameInstance(&Context);
		return IsValid(Game) ? Game->GetSubsystem<UVelbertStartSubsystem>() : nullptr;
	}

	FName FindOnMap(const AVelbertDirector& Director)
	{
		for (TActorIterator<AVelbertStartAt> It(Director.GetWorld()); It; ++It)
		{
			return It->Checkpoint;
		}
		return NAME_None;
	}
}

void UVelbertStartSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if !UE_BUILD_SHIPPING
	// A core ticker: the world stands still while it waits for the start.
	M_Handle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UVelbertStartSubsystem::PressStart), VelbertStartPrivate::LookSeconds);
#endif
}

void UVelbertStartSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(M_Handle);
	Super::Deinitialize();
}

bool UVelbertStartSubsystem::PressStart(const float Seconds)
{
	const AVelbertDirector* const Director = AVelbertDirector::Get(GetGameInstance()->GetWorld());
	if (not IsValid(Director) || Director->GetIsReady())
	{
		return true;
	}
	const bool bIsScripted = FCString::Strifind(FCommandLine::Get(), TEXT("VelbertScript=")) != nullptr;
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

FName UVelbertStartSubsystem::FindRequest(const AVelbertDirector& Director) const
{
	FString Text;
	if (not M_Requested.IsNone())
	{
		return M_Requested;
	}
	if (not bM_HasReadCommandLine && FParse::Value(FCommandLine::Get(), TEXT("VelbertStart="), Text))
	{
		return FName(*Text);
	}
	return VelbertStartPrivate::FindOnMap(Director);
}

const FVelbertCheckpoint* UVelbertStartSubsystem::TakeCheckpoint(const AVelbertDirector& Director)
{
#if UE_BUILD_SHIPPING
	return nullptr;
#else
	UVelbertStartSubsystem* const Start = VelbertStartPrivate::Find(Director);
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
	const FVelbertCheckpoint* const Checkpoint = Director.GetCheckpoints()->Find(Name);
	if (not Checkpoint)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Velbert: no checkpoint %s."), *Name.ToString()));
	}
	return Checkpoint;
#endif
}

bool UVelbertStartSubsystem::Go(AVelbertDirector& Director, const FName Checkpoint)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	UVelbertStartSubsystem* const Start = VelbertStartPrivate::Find(Director);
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
