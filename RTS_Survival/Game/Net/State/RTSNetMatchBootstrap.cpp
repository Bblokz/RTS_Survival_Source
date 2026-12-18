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
#include "RTS_Survival/Units/SquadController.h"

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
	UWorld* const MapSquadWorld = M_MapSquadWorld.Get();
	if (MapSquadWorld != nullptr && M_ActorDestroyedHandle.IsValid())
	{
		MapSquadWorld->RemoveOnActorDestroyedHandler(M_ActorDestroyedHandle);
	}
	M_ActorDestroyedHandle.Reset();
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
	// From the host's own login on, which is the first of a match: a client that joins later must be told which
	// squads of the map are gone by then.
	WatchMapSquadsOf(*World);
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

void URTSNetMatchBootstrap::WatchMapSquadsOf(UWorld& World)
{
	if (M_MapSquadWorld.Get() == &World)
	{
		return;
	}
	UWorld* const PreviousWorld = M_MapSquadWorld.Get();
	if (PreviousWorld != nullptr && M_ActorDestroyedHandle.IsValid())
	{
		PreviousWorld->RemoveOnActorDestroyedHandler(M_ActorDestroyedHandle);
	}
	M_MapSquadWorld = &World;
	M_RemovedMapSquadNames.Reset();
	M_ActorDestroyedHandle = World.AddOnActorDestroyedHandler(
		FOnActorDestroyed::FDelegate::CreateUObject(this, &URTSNetMatchBootstrap::OnWorldActorDestroyed));
}

void URTSNetMatchBootstrap::OnWorldActorDestroyed(AActor* DestroyedActor)
{
	// Only a squad that came with the map: a client has its own copy of exactly those.
	const bool bIsSquadOfMap = DestroyedActor != nullptr && DestroyedActor->IsNetStartupActor()
		&& DestroyedActor->IsA(ASquadController::StaticClass());
	if (bIsSquadOfMap)
	{
		M_RemovedMapSquadNames.AddUnique(DestroyedActor->GetName());
	}
}

const TArray<FString>& URTSNetMatchBootstrap::GetRemovedMapSquadNames(const UWorld* World) const
{
	static const TArray<FString> NoNames;
	return World != nullptr && M_MapSquadWorld.Get() == World ? M_RemovedMapSquadNames : NoNames;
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
