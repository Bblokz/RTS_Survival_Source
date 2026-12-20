// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostRuntimeActors.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTSNetMatchBootstrap.generated.h"

class UCoopFilmPresenter;
class UCoopBerlinHud;
class UCoopMissionView;
class UNetDriver;
struct FRTSMatchStart;

class AActor;
class AController;
class AGameModeBase;
class APlayerController;
class UWorld;
struct FActorsInitializedParams;

/**
 * @brief Starts the host's state stream for every client that joins a networked match: when a remote player has
 * logged in on a host, it spawns one ARTSNetStateChannel owned by that player's controller. Created with every
 * game instance and idle in a standalone game: it has no tick, and its one handler leaves at the first test
 * when the world has no net driver. On a client no player logs in; there it only makes the engine load the
 * classes of arriving actors in the background (SetLoadsNetClassesInBackground), as it does on the host.
 */
UCLASS()
class URTSNetMatchBootstrap : public UGameInstanceSubsystem
{
	GENERATED_BODY()
	friend struct FRTSResumeSession;

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	void InstallStart(UWorld& World);
	TSharedPtr<FRTSMatchStart> Start;
	FRTSNetMapIds MapIds;
	FRTSNetObjectStates Objects;
	FRTSNetDeathLedger Deaths;
	FRTSNetHostEvents& GetHostEvents()
	{
		return M_HostEvents;
	}
	virtual void Deinitialize() override;

	/**
	 * @brief Host of a networked match: the actor names of the squads placed in the map that were destroyed since
	 * the host's own player logged in, oldest first. A client loads the map with every such squad in it, so each
	 * channel tells its client which of them are gone (FRTSNetHostRoster::AddRemovedMapSquad).
	 * @return An empty list for another world than the one that is watched.
	 */
	const TArray<FString>& GetRemovedMapSquadNames(const UWorld* World) const;
	/**
	 * @brief Host of a networked match: level and name of the other map actors a client holds a copy of that
	 * were destroyed since the host's own player logged in (FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold),
	 * oldest first. Each channel tells its client (FRTSNetHostWorldRecords::AddRemovedMapActor).
	 * @return An empty list for another world than the one that is watched.
	 */
	const TArray<FRTSNetMapActorKey>& GetRemovedMapActorKeys(const UWorld* World) const;
	/**
	 * @return Host: destroyed map actors of a told kind that no client is told of, because their level has
	 * another name on every machine (FRTSNetWorldRules::GetIsInLevelNamedAlikeOnBothSides).
	 */
	int32 GetNumRemovalsNotToldForLevel() const { return M_NumRemovalsNotToldForLevel; }

	/**
	 * @return The host's watch over the actors it makes during the match (wrecks, expansions, mines), for the
	 * world that is watched; null for any other world.
	 */
	FRTSNetHostRuntimeActors* FindRuntimeActorsOf(const UWorld* World)
	{
		return World != nullptr && M_MapSquadWorld.Get() == World ? &M_RuntimeActors : nullptr;
	}

	/**
	 * @brief Makes the engine load the class of a replicated actor in the background instead of stopping the
	 * frame for it: the actor's bunches wait in its own channel until the class is there. Both sides of a match
	 * must do it: the host marks which classes a bunch needs, the client waits for them. Set on the world's
	 * own net driver only; a world without one (a standalone game) is left alone. Not with
	 * -RTSNetNoAsyncClassLoad or -RTSNetNoEngineAsyncLoad, which every process of a match must then be given.
	 */
	static void SetLoadsNetClassesInBackground(const UWorld* World);
	/** @brief The same for a net driver that is not its world's yet; only the game's own driver is touched. */
	static void SetLoadsNetClassesInBackgroundOn(UNetDriver* NetDriver);
	/**
	 * @return Whether a client loads the classes the host's world records name ahead of their actors. False
	 * with -RTSNetNoAsyncClassLoad (nothing in the background at all) and with -RTSNetNoClassRecords (the
	 * engine's background loading alone): the two halves can be measured apart.
	 */
	static bool GetLoadsNetClassesAhead();
	/**
	 * @return Whether the engine loads the class of an arriving actor in the background. False with
	 * -RTSNetNoAsyncClassLoad and with -RTSNetNoEngineAsyncLoad (the class records alone).
	 */
	static bool GetUsesEngineBackgroundLoad();

private:
	friend struct FRTSMatchStart;
	friend struct FCoopMatchContext;

	UPROPERTY(Transient)
	TObjectPtr<UCoopMissionView> M_CoopMissionView;

	UPROPERTY(Transient)
	TObjectPtr<UCoopBerlinHud> M_CoopBerlinHud;

	UPROPERTY(Transient)
	TObjectPtr<UCoopFilmPresenter> M_CoopFilmPresenter;
	bool bM_CountedWorld = false;
	FDelegateHandle M_LogoutHandle;
	void OnGuestLogout(AGameModeBase* GameMode, AController* Exiting);
	void OnGameModePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	/** @brief Called for every world whose actors were initialized; a world without a net driver leaves at once. */
	void StopMatchTracking(UWorld& World);
	void OnWorldInitializedActors(const FActorsInitializedParams& Params);
	/** @brief Called for every net driver the process makes: a host that starts to listen late is covered too. */
	void OnNetDriverCreated(UWorld* World, UNetDriver* NetDriver);
	/** @return The wall time the stamps of this world's channels count from; set when its first channel is made. */
	double GetOrStartHostClock(UWorld& World);

	/** @brief Starts recording the squads of the map that are destroyed in this world; once per world. */
	void WatchMapSquadsOf(UWorld& World);
	void OnWorldActorDestroyed(AActor* DestroyedActor);
	void OnWorldActorSpawned(AActor* SpawnedActor);

	void OnRuntimeWorldTick(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	FDelegateHandle M_RuntimeTickHandle;
	FDelegateHandle M_PostLoginHandle;
	FDelegateHandle M_ActorsInitializedHandle;
	FDelegateHandle M_NetDriverCreatedHandle;
	// The world whose destroyed map squads are recorded, and the handler that records them.
	TWeakObjectPtr<UWorld> M_MapSquadWorld;
	FDelegateHandle M_ActorDestroyedHandle;
	FDelegateHandle M_ActorSpawnedHandle;
	// Host only, and only fed while a world is watched: never touched in a standalone game.
	FRTSNetHostRuntimeActors M_RuntimeActors;
	FRTSNetHostEvents M_HostEvents;
	TArray<FString> M_RemovedMapSquadNames;
	TArray<FRTSNetMapActorKey> M_RemovedMapActorKeys;
	int32 M_NumRemovalsNotToldForLevel = 0;
	// The world whose channels stamp from M_HostClockStartSeconds: every channel of one match shares one time base.
	TWeakObjectPtr<UWorld> M_HostClockWorld;
	double M_HostClockStartSeconds = 0.0;
};
