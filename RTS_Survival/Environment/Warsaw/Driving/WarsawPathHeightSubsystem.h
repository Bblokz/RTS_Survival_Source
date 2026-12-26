// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WarsawPathHeightSubsystem.generated.h"

class AAIController;
class AController;
class AVehicleAIController;

/**
 * @brief Lets vehicles on Ger_Warschau count a path point as reached when the navmesh lies a little above the road.
 *
 * The engine compares the height of a path point with the vehicle's "feet", and those lie one half height below the
 * origin of our vehicles, whose origin is on the ground. Of the 1.05 half heights it allows, 5 percent remain: 3.6 cm for
 * a Tiger. The navmesh lies up to 23 cm above the ground, so a tank that has to turn on the spot at a corner turned until
 * its order ended. Measured in Saved/Warsaw/escarpment/height_test.md.
 *
 * Set once per vehicle when its controller takes over; no tick, no other map.
 * Console: rts.Warsaw.PathPointHeightToleranceCm (25; 0 = engine default), also for vehicles that already drive.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawPathHeightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** @brief For vehicles that already drive, after the console value changed. */
	void ApplyToAllVehicles() const;

	/** @brief The share of its half height that the reach test allows this pawn; the engine default when switched off. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Driving")
	static float GetHalfHeightMultiplier(const APawn* Pawn);

	/** @brief The engine's own reach test for a path point, for the map test. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Driving")
	static bool GetIsPathPointInReach(const AAIController* Controller, const FVector& PathPoint, float RadiusCm);

private:
	void OnActorSpawned(AActor* Actor);

	void WatchController(AVehicleAIController* Controller);

	UFUNCTION()
	void OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	static void ApplyTo(const AVehicleAIController& Controller);

	FDelegateHandle M_ActorSpawnedHandle;
};
