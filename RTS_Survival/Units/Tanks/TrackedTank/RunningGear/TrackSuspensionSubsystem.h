// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TrackSuspensionSubsystem.generated.h"

class UTrackSuspensionComponent;

/**
 * @brief Works the springs of all vehicles with a UTrackSuspensionComponent out together on several cores. The physics
 * thread steps vehicles one after the other, and looking up the ground under twenty wheels each would hold it up.
 * Also keeps the engine from posing their meshes a second time after the physics.
 */
UCLASS()
class UTrackSuspensionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterSuspension(UTrackSuspensionComponent* Suspension);
	// Waits for a running batch, so the component may be destroyed afterwards.
	void UnregisterSuspension(UTrackSuspensionComponent* Suspension);

	/** Physics thread: called by the first vehicle of a physics step that has no fresh result yet. */
	void SolveAll_PhysicsThread(float DeltaTime);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	/** On a guest the host moves the hulls; keeps their wheels on the ground and leans them with it. */
	void UpdateVehiclesPlacedByHost(float DeltaTime);

	FCriticalSection M_Lock;
	// Not owned; every component takes itself off the list when it ends play. Only the game thread changes the list, so
	// it reads it without the lock; the physics thread holds the lock while it works.
	TArray<UTrackSuspensionComponent*> M_Suspensions;
};
