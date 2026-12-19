// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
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
class UMissionArrivalForceSubsystem : public UWorldSubsystem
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
	ANomadicVehicle* GetArrivalHQ() const { return M_Arrivals[FRTSMatchSlots::Host].HQ.Get(); }

private:
	bool Start(UMissionArrivalForceData* ArrivalForce);

	// ----- HQ -----
	void StartHQ(const uint8 Player);
	void OnHQSpawned(const uint8 Player, AActor* SpawnedActor);
	/** @brief Keep deployment and drop-off setup with the economic owner.
	 * @param Player Seat receiving the base.
	 * @param HQ Existing or newly delivered base.
	 * @param bGrantProfileStart Apply solo profile resources for a new HQ.
	 */
	void TakeOverHQ(const uint8 Player, ANomadicVehicle* HQ, const bool bGrantProfileStart);
	void DeployHQ(const uint8 Player) const;
	void OnHQFinishedDeploying(const uint8 Player);

	// ----- Columns -----
	void ScheduleColumns(const uint8 Player);
	/** @brief Carry ownership through both async spawn paths before BeginPlay.
	 * @param Player Seat receiving the column.
	 * @param Unit Authored variant and training option.
	 * @param EntryIndex Entry in the arrival asset.
	 * @param SlotIndex Formation slot within this column.
	 */
	void SpawnUnit(const uint8 Player, const FMissionArrivalUnit& Unit, const int32 EntryIndex, const int32 SlotIndex);
	void OnUnitSpawned(const uint8 Player, AActor* SpawnedActor, const int32 EntryIndex, const int32 SlotIndex);
	/** @brief Let squad assembly finish before issuing the formation order.
	 * @param Player Seat defining the formation offset.
	 * @param WeakUnit Vehicle or squad awaiting orders.
	 * @param EntryIndex Entry in the arrival asset.
	 * @param SlotIndex Formation slot within this column.
	 * @param SecondsWaited Elapsed assembly time, negative before the first order.
	 */
	void TryOrderToSlot(const uint8 Player, TWeakObjectPtr<AActor> WeakUnit, const int32 EntryIndex, const int32 SlotIndex,
	                    const float SecondsWaited);
	FVector GetSlotLocation(const uint8 Player, const int32 EntryIndex, const int32 SlotIndex) const;
	FVector GetColumnForward(const int32 EntryIndex) const;
	// The facing of the entry's line at the gather point: LineYaw when set, else the drive direction.
	FVector GetLineForward(const int32 EntryIndex) const;
	void OrderHarvest(AActor* Harvester) const;

	FVector GetGroundLocation(const FVector& Point) const;

	UPROPERTY()
	TObjectPtr<UMissionArrivalForceData> M_Data = nullptr;

	struct FArrival
	{
		TWeakObjectPtr<ANomadicVehicle> HQ;
		FVector Offset = FVector::ZeroVector;

		// Harvesters that arrived before the HQ (their drop-off) stood; ordered to harvest when it does.
		TArray<TWeakObjectPtr<AActor>> WaitingHarvesters;
		bool bHasHQDeployed = false;
	};

	FArrival M_Arrivals[RTSPlayers::PlayerArraySize];
	bool GetIsValidData() const;

	bool bM_HasStarted = false;
};
