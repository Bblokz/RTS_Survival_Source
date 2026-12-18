// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RTSNetMatchBootstrap.generated.h"

class AActor;
class AGameModeBase;
class APlayerController;
class UWorld;

/**
 * @brief Starts the host's state stream for every client that joins a networked match: when a remote player has
 * logged in on a host, it spawns one ARTSNetStateChannel owned by that player's controller. Created with every
 * game instance and idle in a standalone game: it has no tick, and its one handler leaves at the first test
 * when the world has no net driver. Does nothing on a client, where no player logs in.
 */
UCLASS()
class URTSNetMatchBootstrap : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * @brief Host of a networked match: the actor names of the squads placed in the map that were destroyed since
	 * the host's own player logged in, oldest first. A client loads the map with every such squad in it, so each
	 * channel tells its client which of them are gone (FRTSNetHostRoster::AddRemovedMapSquad).
	 * @return An empty list for another world than the one that is watched.
	 */
	const TArray<FString>& GetRemovedMapSquadNames(const UWorld* World) const;

private:
	void OnGameModePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	/** @return The wall time the stamps of this world's channels count from; set when its first channel is made. */
	double GetOrStartHostClock(UWorld& World);

	/** @brief Starts recording the squads of the map that are destroyed in this world; once per world. */
	void WatchMapSquadsOf(UWorld& World);
	void OnWorldActorDestroyed(AActor* DestroyedActor);

	FDelegateHandle M_PostLoginHandle;
	// The world whose destroyed map squads are recorded, and the handler that records them.
	TWeakObjectPtr<UWorld> M_MapSquadWorld;
	FDelegateHandle M_ActorDestroyedHandle;
	TArray<FString> M_RemovedMapSquadNames;
	// The world whose channels stamp from M_HostClockStartSeconds: every channel of one match shares one time base.
	TWeakObjectPtr<UWorld> M_HostClockWorld;
	double M_HostClockStartSeconds = 0.0;
};
