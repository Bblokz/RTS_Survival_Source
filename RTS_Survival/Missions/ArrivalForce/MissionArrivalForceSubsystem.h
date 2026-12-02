// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "MissionArrivalForceSubsystem.generated.h"

class ANomadicVehicle;
class UMissionArrivalForceData;
struct FMissionArrivalUnit;

/**
 * @brief Runs a mission's opening arrival force (UMissionArrivalForceData): spawns and deploys the HQ, then brings in
 * the faction's columns from their entry points to spots round the HQ, one unit per SpawnIntervalSeconds per column.
 * Harvesters are ordered to harvest the nearest Radixite once the HQ has finished deploying.
 */
UCLASS()
class RTS_SURVIVAL_API UMissionArrivalForceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Starts the arrival force once per world (later calls report an error and do nothing).
	 * @param WorldContextObject Any object in the mission world.
	 * @param ArrivalForce The HQ spot, entry points and per-faction units.
	 * @return False when it could not start (no data, no spawner, already started).
	 */
	UFUNCTION(BlueprintCallable, Category = "Mission|Arrival", meta = (WorldContext = "WorldContextObject"))
	static bool StartArrivalForce(const UObject* WorldContextObject, UMissionArrivalForceData* ArrivalForce);

	/** @return The HQ the arrival force spawned or took over, or null. */
	UFUNCTION(BlueprintPure, Category = "Mission|Arrival")
	ANomadicVehicle* GetArrivalHQ() const { return M_HQ.Get(); }

private:
	bool Start(UMissionArrivalForceData* ArrivalForce);

	// ----- HQ -----
	void StartHQ();
	void OnHQSpawned(AActor* SpawnedActor);
	void TakeOverHQ(ANomadicVehicle* HQ, const bool bGrantProfileStart);
	void DeployHQ() const;
	void OnHQFinishedDeploying();

	// ----- Columns -----
	void ScheduleColumns();
	void SpawnUnit(const FMissionArrivalUnit& Unit, const int32 EntryIndex, const int32 SlotIndex);
	void OnUnitSpawned(AActor* SpawnedActor, const int32 EntryIndex, const int32 SlotIndex);
	void TryOrderToSlot(TWeakObjectPtr<AActor> WeakUnit, const int32 EntryIndex, const int32 SlotIndex,
	                    const float SecondsWaited);
	FVector GetSlotLocation(const int32 EntryIndex, const int32 SlotIndex) const;
	FVector GetColumnForward(const int32 EntryIndex) const;
	// The facing of the entry's line at the gather point: LineYaw when set, else the drive direction.
	FVector GetLineForward(const int32 EntryIndex) const;
	void OrderHarvest(AActor* Harvester) const;

	FVector GetGroundLocation(const FVector& Point) const;

	UPROPERTY()
	TObjectPtr<UMissionArrivalForceData> M_Data = nullptr;

	TWeakObjectPtr<ANomadicVehicle> M_HQ;

	// Harvesters that arrived before the HQ (their drop-off) stood; ordered to harvest when it does.
	TArray<TWeakObjectPtr<AActor>> M_WaitingHarvesters;

	bool bM_HasStarted = false;
	bool bM_HasHQDeployed = false;
};
