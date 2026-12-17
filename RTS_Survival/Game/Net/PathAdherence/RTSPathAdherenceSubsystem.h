// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSPathAdherenceSubsystem.generated.h"

namespace RTSPathAdherence
{
	class FMeasurement;
}

/**
 * @brief Host-only measurement for the "path plus progress" movement format
 * (Docs/Multiplayer/HostModel_Design_Multiplayer.md section 5.2): every tenth of a game second it looks at every
 * moving vehicle, soldier, squad and team weapon and sums up how far each is from its own navigation path, how
 * often a host would have to correct a constant-speed prediction of its progress, how often its path changes and
 * how well "face along the path" matches its real yaw. Only created with -PathAdherenceMeasure; started by
 * Source/Tools/Multiplayer/run_path_adherence.ps1, or added to the command line of any other map run.
 * Logs "RTS_PATH_ADHERENCE kind=..." lines every 10 game seconds and at the end, then one RESULT line.
 * It only reads the game, with two exceptions that each need their own switch: -PathAdherenceStartGame presses
 * the start button and unpauses, -PathAdherenceDriveUnits spawns units and orders them around a loop.
 * See Docs/Multiplayer/PathAdherence_Measurement_Multiplayer.md for what every number means.
 */
UCLASS()
class URTSPathAdherenceSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// The game boots paused behind its start button; the measurement has to tick to press it.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	// Owned; exists between Initialize and Deinitialize in builds with map tests, never in a shipping build.
	RTSPathAdherence::FMeasurement* M_Measurement = nullptr;
};
