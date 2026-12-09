// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RadixitePoolTestSubsystem.generated.h"

class ACPPResourceMaster;
class UHarvester;
class URadixitePoolCrystalsComponent;

UENUM()
enum class ERadixitePoolTestPhase : uint8
{
	Inactive,
	WaitingForStart,
	// Pools spawned; the navmesh takes in their nav blocks and crystals.
	WaitingForNav,
	// One player harvester per pool cuts a spread of its crystals, one after the other.
	Harvesting,
	// Two crystals of the first pool were emptied, one with a unit standing on its spot.
	WaitingForRegrow,
	// The blocking unit is gone: the blocked spot must regrow now.
	WaitingForUnblockedRegrow,
	// A harvester cuts a regrown crystal.
	HarvestingRegrown
};

/** One pool under test with its harvester and the crystals it still has to cut. */
USTRUCT()
struct FRadixitePoolTestPool
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Pool;

	UPROPERTY()
	TWeakObjectPtr<URadixitePoolCrystalsComponent> Crystals;

	UPROPERTY()
	TWeakObjectPtr<AActor> HarvesterActor;

	UPROPERTY()
	TWeakObjectPtr<UHarvester> Harvester;

	FString Name;
	TArray<int32> SlotsToHarvest;
	int32 NextHarvest = 0;
	int32 CurrentSlot = INDEX_NONE;
	float OrderTime = 0.f;
	bool bIsDone = false;
};

/**
 * @brief Map test of the radixite crater pools, started with -RadixitePoolValidate (default map RTS_ToCopySmall).
 * Spawns the three BP_RadixitePool_* Blueprints with a short regrowth delay and checks that:
 * - every crystal spot holds a registered, harvestable crystal;
 * - every crystal gives a harvest spot within reach that Pz I and Pz IV harvesters can drive to from all four sides;
 * - real harvesters cut a spread of rim and field crystals of every pool;
 * - emptied crystals regrow with the pool's amount share, a unit or a placed prop on a spot holds its regrowth back,
 *   and a regrown crystal is harvested again.
 * Logs RTS_RADIXITE_POOL_TEST ... RESULT.
 */
UCLASS()
class RTS_SURVIVAL_API URadixitePoolTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	void TickWaitingForStart();
	void TickWaitingForNav();
	void TickHarvesting();
	void TickWaitingForRegrow();
	void TickWaitingForUnblockedRegrow();
	void TickHarvestingRegrown();
	void TickExitPending();

	bool SpawnPools();
	void CheckSlotsAndReach(FRadixitePoolTestPool& TestPool);
	/** @return Whether the pool's harvester was ordered onto the crystal in the slot. */
	bool OrderHarvest(FRadixitePoolTestPool& TestPool, int32 SlotIndex);
	void DrainCrystal(ACPPResourceMaster* Crystal) const;
	AActor* SpawnHarvester(const FVector& Location, const FVector& FacingTarget) const;
	AActor* SpawnHarvesterOfClass(const TCHAR* ClassPath, const FVector& Location, const FVector& FacingTarget) const;
	AActor* SpawnPropBlocker(const FVector& Location) const;
	void StartGameAndUnpause() const;
	float GetPhaseSeconds() const;
	void EnterPhase(ERadixitePoolTestPhase NewPhase);
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void Finish();

	ERadixitePoolTestPhase M_Phase = ERadixitePoolTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;

	UPROPERTY()
	TArray<FRadixitePoolTestPool> M_Pools;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Blocker;

	// A Pz IV harvester (medium tank nav agent) for the reach check; the pool harvesters are Pz I (light agent).
	UPROPERTY()
	TWeakObjectPtr<AActor> M_MediumHarvesterActor;

	UPROPERTY()
	TWeakObjectPtr<UHarvester> M_MediumHarvester;

	// Stands in for a building or wreck placed on an emptied spot: a non-unit actor must hold regrowth back too.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_PropBlocker;

	// First pool: the spot emptied freely and the spot emptied under the blocker.
	int32 M_FreeSlot = INDEX_NONE;
	int32 M_BlockedSlot = INDEX_NONE;
	int32 M_PropBlockedSlot = INDEX_NONE;
	int32 M_FreeSlotAmountBefore = 0;
	float M_FreeSlotScaleBefore = 0.f;

	int32 M_FailedCheckCount = 0;
	bool bM_IsExitPending = false;
	int32 M_ExitFramesLeft = 0;
};
