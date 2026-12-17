// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSFireMeasureSubsystem.generated.h"

namespace RTSFireMeasure
{
	class FMeasurement;
}

/**
 * @brief Host-only measurement of what weapon fire and infantry formation would cost on the network
 * (Docs/Multiplayer/HostModel_Design_Multiplayer.md decisions D14, D15 and D16): it counts shots, shells, firing
 * states, target changes, damage and deaths per kind of weapon, and how far every soldier is from a slot in its
 * squad's formation. Only created with -FireMeasure; started by Source/Tools/Multiplayer/run_fire_measure.ps1, or
 * added to the command line of any other map run.
 * Logs "RTS_FIRE_MEASURE ..." lines every 10 game seconds and at the end, then one RESULT line.
 * It only reads the game, with two exceptions that each need their own switch: -FireMeasureStartGame presses the
 * start button and unpauses, -FireMeasureDrive spawns two small forces and makes them fight.
 * See Docs/Multiplayer/FireRates_FormationOffsets_Measurement_Multiplayer.md for what every number means.
 */
UCLASS()
class URTSFireMeasureSubsystem : public UTickableWorldSubsystem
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
	RTSFireMeasure::FMeasurement* M_Measurement = nullptr;
};
