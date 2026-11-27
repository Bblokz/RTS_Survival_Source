// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/UnitData/UnitCost.h"

#include "MissionTestStartAtStage.generated.h"

class ATankMaster;
class UMissionBase;

/** @brief An actor class near a spot that the test start kills, e.g. a gate the skipped stages would have destroyed. */
USTRUCT(BlueprintType)
struct FMissionTestKillSpot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Test Start")
	TSubclassOf<AActor> ActorClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Test Start")
	FVector Location = FVector::ZeroVector;

	// 2D reach around Location.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Test Start", meta = (ClampMin = "0.0"))
	float Radius = 1500.f;
};

/**
 * @brief Test tool: place one in a mission map and play to start the map at a later stage. When the mission manager
 * starts the map's missions it finds this actor, marks MissionClassesToSkip as completed without running them,
 * starts StartAtMissionClass at once (ignoring its trigger) and sets the world up as those stages would have left it:
 * kills the base targets of skipped "secure the line" stages and the KillSpots, removes every enemy tank, soldier and
 * aircraft, places the player HQ already deployed and spawns the player's vehicles for the faction played.
 * Editor builds only; in a packaged game it does nothing. Remove it from the map before shipping.
 * @note Put a Blueprint child in the map and fill its mission classes and vehicle lists; nothing is needed in its graph.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API AMissionTestStartAtStage : public AActor
{
	GENERATED_BODY()

public:
	AMissionTestStartAtStage();

	bool GetIsTestStartEnabled() const { return bEnabled; }
	TSubclassOf<UMissionBase> GetStartAtMissionClass() const { return StartAtMissionClass; }
	const TArray<TSubclassOf<UMissionBase>>& GetMissionClassesToSkip() const { return MissionClassesToSkip; }

	/**
	 * @brief Called by AMissionManager right before it activates the remaining missions.
	 * @param SkippedMissions The skipped mission objects (never activated); their settings still describe the map.
	 */
	void PrepareWorldForStartMission(const TArray<UMissionBase*>& SkippedMissions);

	/** @brief Called by AMissionManager right after the start mission was activated. */
	void OnStartMissionActivated(UMissionBase* StartMission);

	// ---- What the test start did (tests and the details panel during PIE) ----
	UFUNCTION(BlueprintPure, Category = "Test Start")
	bool GetHasApplied() const { return bM_HasApplied; }

	// Base targets and kill-spot actors killed through damage.
	UFUNCTION(BlueprintPure, Category = "Test Start")
	int32 GetKilledActorCount() const { return M_KilledActorCount; }

	UFUNCTION(BlueprintPure, Category = "Test Start")
	int32 GetRemovedEnemyUnitCount() const { return M_RemovedEnemyUnitCount; }

	UFUNCTION(BlueprintPure, Category = "Test Start")
	AActor* GetSpawnedPlayerHQ() const { return M_SpawnedHQ.Get(); }

	UFUNCTION(BlueprintPure, Category = "Test Start")
	int32 GetRequestedVehicleCount() const { return M_RequestedVehicleCount; }

	UFUNCTION(BlueprintPure, Category = "Test Start")
	TArray<AActor*> GetSpawnedVehicles() const;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start")
	bool bEnabled = true;

	// The stage to play from; started at once, its trigger is ignored.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start")
	TSubclassOf<UMissionBase> StartAtMissionClass;

	// Earlier stages: never started, counted as completed (triggers and safety nets that watch them see them done).
	// A skipped mission's NextMission chain is skipped with it, up to the start mission if it is in that chain.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start")
	TArray<TSubclassOf<UMissionBase>> MissionClassesToSkip;

	// ---- World ----
	// Kills the targets of skipped USecureBaseMission stages (their buildings in the target area).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|World")
	bool bKillSkippedSecureBaseTargets = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|World")
	TArray<FMissionTestKillSpot> KillSpots;

	// Removes (without death effects) every tank, nomadic, soldier and aircraft of the AI players.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|World")
	bool bRemoveEnemyUnits = true;

	// ---- Player HQ ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player HQ")
	bool bSpawnDeployedPlayerHQ = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player HQ",
		meta = (EditCondition = "bSpawnDeployedPlayerHQ"))
	FVector HQLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player HQ",
		meta = (EditCondition = "bSpawnDeployedPlayerHQ"))
	FRotator HQRotation = FRotator::ZeroRotator;

	// Given with the HQ, as the stage that delivers it would (ACPPController::MissionOnHqSpawned).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player HQ",
		meta = (EditCondition = "bSpawnDeployedPlayerHQ"))
	FUnitCost HQResourceBonus;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player HQ",
		meta = (EditCondition = "bSpawnDeployedPlayerHQ"))
	bool bMoveCameraToHQ = true;

	// ---- Player vehicles ----
	// Spawned when the player plays the Strike Division.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player Vehicles")
	TArray<TSoftClassPtr<ATankMaster>> StrikeDivisionVehicles;

	// Spawned for every other faction.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player Vehicles")
	TArray<TSoftClassPtr<ATankMaster>> OtherFactionVehicles;

	// The vehicles stand around here, each on a navmesh spot clear of buildings and of each other.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player Vehicles")
	FVector VehicleSpawnCentre = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player Vehicles", meta = (ClampMin = "100.0"))
	float VehicleSpacing = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Player Vehicles")
	float VehicleYaw = 0.f;

	// ---- Start mission ----
	// USovietCounterattackMission only: skips the dig-in intro AND the prepare countdown, so the waves come at once.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Test Start|Start Mission")
	bool bSkipCounterattackPreparation = false;

private:
	bool bM_HasApplied = false;
	int32 M_KilledActorCount = 0;
	int32 M_RemovedEnemyUnitCount = 0;
	int32 M_RequestedVehicleCount = 0;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_SpawnedHQ;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_SpawnedVehicles;

	void ShowTestStartWarning() const;
	void KillSecureBaseTargets(const TArray<UMissionBase*>& SkippedMissions);
	void KillActorsAtSpots();
	void RemoveEnemyUnits();
	void SpawnDeployedPlayerHQ();
	void SpawnPlayerVehicles();
	TArray<FVector> PickVehicleSpots(int32 Count) const;
	void MoveCameraToHQ() const;
	void OnVehicleSpawned(AActor* SpawnedActor, int32 SpawnIndex);
	/** @return True when the actor was alive and took the killing damage. */
	static bool KillThroughDamage(AActor* Actor);
	/** @return True when the unit was alive and was removed. */
	static bool RemoveUnitSilently(AActor* Unit);
};
