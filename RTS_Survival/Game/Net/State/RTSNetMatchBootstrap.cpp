// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Game/Players/RTSLocalViewer.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Units/SquadController.h"

namespace RTSNetMatchBootstrapPrivate
{
	// One time base per match: the clock epoch only counts up when the host has to change it mid-match.
	constexpr uint8 MatchClockEpoch = 0;
	// Command line of every process of a match: the engine loads the class of an arriving actor on the spot, as
	// it does without this code, and a client loads no class ahead. For the test that proves what the
	// background loading does.
	const TCHAR* const NoAsyncClassLoadSwitch = TEXT("RTSNetNoAsyncClassLoad");
	// Command line of the client: the class records of the host are not acted on; the engine's background
	// loading stays as it is. Tells what the engine's part does alone.
	const TCHAR* const NoClassRecordsSwitch = TEXT("RTSNetNoClassRecords");
	// Command line of every process of a match: the engine loads the class of an arriving actor on the spot;
	// the class records are still sent and acted on. Tells what the records do alone.
	const TCHAR* const NoEngineAsyncLoadSwitch = TEXT("RTSNetNoEngineAsyncLoad");
}

void URTSNetMatchBootstrap::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_LogoutHandle = FGameModeEvents::OnGameModeLogoutEvent().AddUObject(this, &URTSNetMatchBootstrap::OnGuestLogout);
	M_PostLoginHandle = FGameModeEvents::OnGameModePostLoginEvent().AddUObject(
		this, &URTSNetMatchBootstrap::OnGameModePostLogin);
	M_ActorsInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(
		this, &URTSNetMatchBootstrap::OnWorldInitializedActors);
	M_NetDriverCreatedHandle = FWorldDelegates::OnNetDriverCreated.AddUObject(
		this, &URTSNetMatchBootstrap::OnNetDriverCreated);
}

void URTSNetMatchBootstrap::OnNetDriverCreated(UWorld* World, UNetDriver* NetDriver)
{
	// A standalone game makes no game net driver and never comes here with one.
	SetLoadsNetClassesInBackgroundOn(NetDriver);
}

void URTSNetMatchBootstrap::OnWorldInitializedActors(const FActorsInitializedParams& Params)
{
	const UWorld* const World = Params.World;
	// A standalone game leaves here. Host and client both pass: the net driver is the world's before its actors
	// are initialized (UEngine::LoadMap), so this comes before the first actor is sent or received.
	if (not FRTSNetRole::GetIsNetworkedMatch(World) || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	if (not bM_CountedWorld)
	{
		bM_CountedWorld = true;
		++FRTSPlayerStates::NetworkWorlds;
	}
	SetLoadsNetClassesInBackground(World);
	if (FRTSNetHostEvents::Requested(World))
	{
		MapIds.Start(*Params.World);
		Objects = FRTSNetObjectStates();
		Deaths = FRTSNetDeathLedger();
		if (not M_RuntimeTickHandle.IsValid())
		{
			M_RuntimeTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(
				this, &URTSNetMatchBootstrap::OnRuntimeWorldTick);
		}
	}
}

void URTSNetMatchBootstrap::SetLoadsNetClassesInBackground(const UWorld* World)
{
	SetLoadsNetClassesInBackgroundOn(World != nullptr ? World->GetNetDriver() : nullptr);
}

void URTSNetMatchBootstrap::SetLoadsNetClassesInBackgroundOn(UNetDriver* NetDriver)
{
	// Only the driver the game's actors travel on: not a replay's, not a beacon's.
	const bool bIsGameDriver = NetDriver != nullptr && NetDriver->NetDriverName == NAME_GameNetDriver
		&& NetDriver->GuidCache.IsValid();
	if (not bIsGameDriver || not GetUsesEngineBackgroundLoad())
	{
		return;
	}
	NetDriver->GuidCache->SetAsyncLoadMode(FNetGUIDCache::EAsyncLoadMode::ForceEnable);
}

bool URTSNetMatchBootstrap::GetLoadsNetClassesAhead()
{
	using namespace RTSNetMatchBootstrapPrivate;
	static const bool bIsSwitchedOff = FParse::Param(FCommandLine::Get(), NoAsyncClassLoadSwitch)
		|| FParse::Param(FCommandLine::Get(), NoClassRecordsSwitch);
	return not bIsSwitchedOff;
}

bool URTSNetMatchBootstrap::GetUsesEngineBackgroundLoad()
{
	using namespace RTSNetMatchBootstrapPrivate;
	static const bool bIsSwitchedOff = FParse::Param(FCommandLine::Get(), NoAsyncClassLoadSwitch)
		|| FParse::Param(FCommandLine::Get(), NoEngineAsyncLoadSwitch);
	return not bIsSwitchedOff;
}

void URTSNetMatchBootstrap::Deinitialize()
{
	if (bM_CountedWorld)
	{
		--FRTSPlayerStates::NetworkWorlds;
		bM_CountedWorld = false;
	}
	FGameModeEvents::OnGameModeLogoutEvent().Remove(M_LogoutHandle);
	MapIds.StopWatching();
	if (M_PostLoginHandle.IsValid())
	{
		FGameModeEvents::OnGameModePostLoginEvent().Remove(M_PostLoginHandle);
	}
	M_PostLoginHandle.Reset();
	FWorldDelegates::OnWorldPostActorTick.Remove(M_RuntimeTickHandle);
	M_RuntimeTickHandle.Reset();
	if (M_ActorsInitializedHandle.IsValid())
	{
		FWorldDelegates::OnWorldInitializedActors.Remove(M_ActorsInitializedHandle);
	}
	M_ActorsInitializedHandle.Reset();
	if (M_NetDriverCreatedHandle.IsValid())
	{
		FWorldDelegates::OnNetDriverCreated.Remove(M_NetDriverCreatedHandle);
	}
	M_NetDriverCreatedHandle.Reset();
	UWorld* const MapSquadWorld = M_MapSquadWorld.Get();
	if (MapSquadWorld != nullptr && M_ActorDestroyedHandle.IsValid())
	{
		MapSquadWorld->RemoveOnActorDestroyedHandler(M_ActorDestroyedHandle);
	}
	M_ActorDestroyedHandle.Reset();
	if (MapSquadWorld != nullptr && M_ActorSpawnedHandle.IsValid())
	{
		MapSquadWorld->RemoveOnActorSpawnedHandler(M_ActorSpawnedHandle);
	}
	M_ActorSpawnedHandle.Reset();
	Super::Deinitialize();
}

void URTSNetMatchBootstrap::OnGuestLogout(AGameModeBase* GameMode, AController* Exiting)
{
	if (not IsValid(GameMode) || GameMode->GetGameInstance() != GetGameInstance() || not Exiting)
	{
		return;
	}
	auto* const Slots = GameMode->GetWorld()->GetSubsystem<URTSPlayerStatesSubsystem>();
	if (Slots && Slots->GetControllerOfPlayer(RTSLocalViewer::Guest) == Exiting)
	{
		Slots->UnregisterPlayer(RTSLocalViewer::Guest);
	}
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
	if (FRTSNetHostEvents::Enabled(World) && not FRTSNetMapIds::Get(World))
	{
		MapIds.Start(*World);
		Objects = FRTSNetObjectStates();
		Deaths = FRTSNetDeathLedger();
	}
	WatchMapSquadsOf(*World);
	// Again here for a world that only started to listen after its actors were initialized.
	SetLoadsNetClassesInBackground(World);
	// The host's own player logs in too; only a player behind a connection gets a channel.
	if (Cast<UNetConnection>(NewPlayer->Player) == nullptr)
	{
		return;
	}
	if (auto* const Slots = World->GetSubsystem<URTSPlayerStatesSubsystem>())
	{
		Slots->RegisterPlayerController(RTSLocalViewer::Guest, Cast<ACPPController>(NewPlayer));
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
	if (PreviousWorld != nullptr && M_ActorSpawnedHandle.IsValid())
	{
		PreviousWorld->RemoveOnActorSpawnedHandler(M_ActorSpawnedHandle);
	}
	M_MapSquadWorld = &World;
	if (not M_RuntimeTickHandle.IsValid())
	{
		M_RuntimeTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(
			this, &URTSNetMatchBootstrap::OnRuntimeWorldTick);
	}
	M_RemovedMapSquadNames.Reset();
	M_RemovedMapActorKeys.Reset();
	M_NumRemovalsNotToldForLevel = 0;
	M_ActorDestroyedHandle = World.AddOnActorDestroyedHandler(
		FOnActorDestroyed::FDelegate::CreateUObject(this, &URTSNetMatchBootstrap::OnWorldActorDestroyed));
	// What the host makes from here on (and made before its login) that clients must be shown.
	M_RuntimeActors.StartMatch(World);
	M_ActorSpawnedHandle = World.AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &URTSNetMatchBootstrap::OnWorldActorSpawned));
}

void URTSNetMatchBootstrap::OnRuntimeWorldTick(UWorld* World, ELevelTick, float)
{
	if (MapIds.Count == INDEX_NONE && FRTSNetMapIds::Get(World) == &MapIds)
	{
		MapIds.Finish(*World);
	}
	// No channel may be polling between clients. Keep the late-join snapshot current anyway.
	if (FindRuntimeActorsOf(World) != nullptr)
	{
		M_RuntimeActors.Update(FPlatformTime::Seconds());
	}
}

void URTSNetMatchBootstrap::OnWorldActorSpawned(AActor* SpawnedActor)
{
	if (SpawnedActor != nullptr)
	{
		M_RuntimeActors.OnActorSpawned(*SpawnedActor);
	}
}

void URTSNetMatchBootstrap::OnWorldActorDestroyed(AActor* DestroyedActor)
{
	if (DestroyedActor != nullptr)
	{
		M_RuntimeActors.OnActorDestroyed(*DestroyedActor);
	}
	// Only a squad that came with the map: a client has its own copy of exactly those.
	const bool bIsSquadOfMap = DestroyedActor != nullptr && DestroyedActor->IsNetStartupActor()
		&& DestroyedActor->IsA(ASquadController::StaticClass());
	if (bIsSquadOfMap)
	{
		M_RemovedMapSquadNames.AddUnique(DestroyedActor->GetName());
		return;
	}
	if (DestroyedActor == nullptr || not FRTSNetWorldRules::GetIsMapActorOfToldKind(*DestroyedActor))
	{
		return;
	}
	if (not FRTSNetWorldRules::GetIsInLevelNamedAlikeOnBothSides(*DestroyedActor))
	{
		// A client could not find the level by the name this side has for it.
		++M_NumRemovalsNotToldForLevel;
		return;
	}
	M_RemovedMapActorKeys.AddUnique(FRTSNetWorldRules::MakeMapActorKey(*DestroyedActor));
}

const TArray<FRTSNetMapActorKey>& URTSNetMatchBootstrap::GetRemovedMapActorKeys(const UWorld* World) const
{
	static const TArray<FRTSNetMapActorKey> NoKeys;
	return World != nullptr && M_MapSquadWorld.Get() == World ? M_RemovedMapActorKeys : NoKeys;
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
