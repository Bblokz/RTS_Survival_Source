// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetMatchBootstrap.h"

#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace RTSNetMatchBootstrapPrivate
{
	// One time base per match: the clock epoch only counts up when the host has to change it mid-match.
	constexpr uint8 MatchClockEpoch = 0;
}

void URTSNetMatchBootstrap::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_PostLoginHandle = FGameModeEvents::OnGameModePostLoginEvent().AddUObject(
		this, &URTSNetMatchBootstrap::OnGameModePostLogin);
}

void URTSNetMatchBootstrap::Deinitialize()
{
	if (M_PostLoginHandle.IsValid())
	{
		FGameModeEvents::OnGameModePostLoginEvent().Remove(M_PostLoginHandle);
	}
	M_PostLoginHandle.Reset();
	Super::Deinitialize();
}

void URTSNetMatchBootstrap::OnGameModePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	if (not IsValid(GameMode) || not IsValid(NewPlayer))
	{
		return;
	}
	UWorld* const World = GameMode->GetWorld();
	// A standalone game leaves here.
	if (not FRTSNetRole::GetIsNetworkedMatch(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	// The event is shared by every game instance of the process; each instance serves its own world.
	if (World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	// The host's own player logs in too; only a player behind a connection gets a channel.
	if (Cast<UNetConnection>(NewPlayer->Player) == nullptr)
	{
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = NewPlayer;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARTSNetStateChannel* const Channel = World->SpawnActor<ARTSNetStateChannel>(SpawnParameters);
	if (not IsValid(Channel))
	{
		return;
	}
	Channel->InitHostClock(GetOrStartHostClock(*World), RTSNetMatchBootstrapPrivate::MatchClockEpoch);
}

double URTSNetMatchBootstrap::GetOrStartHostClock(UWorld& World)
{
	if (M_HostClockWorld.Get() != &World)
	{
		M_HostClockWorld = &World;
		M_HostClockStartSeconds = FPlatformTime::Seconds();
	}
	return M_HostClockStartSeconds;
}
