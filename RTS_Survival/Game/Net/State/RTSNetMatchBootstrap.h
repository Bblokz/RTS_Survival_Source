// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RTSNetMatchBootstrap.generated.h"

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

private:
	void OnGameModePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	/** @return The wall time the stamps of this world's channels count from; set when its first channel is made. */
	double GetOrStartHostClock(UWorld& World);

	FDelegateHandle M_PostLoginHandle;
	// The world whose channels stamp from M_HostClockStartSeconds: every channel of one match shares one time base.
	TWeakObjectPtr<UWorld> M_HostClockWorld;
	double M_HostClockStartSeconds = 0.0;
};
