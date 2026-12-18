// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"

#include "RadixitePoolCrystalsComponent.generated.h"

class ACPPResourceMaster;
struct FRTSNetPoolSlot;
class UNiagaraSystem;
class USoundBase;

/** How the crystals of one radixite crater pool grow back after a harvester emptied them. */
USTRUCT(BlueprintType)
struct FRadixitePoolRegrowthSettings
{
	GENERATED_BODY()

	// When false an emptied crystal stays gone, like a normal field crystal.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth")
	bool bRegrow = true;

	// Seconds from the moment a crystal is emptied (or destroyed) until a new crystal starts growing in its place.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth",
		meta = (ClampMin = "1.0", Units = "s", EditCondition = "bRegrow"))
	float RegrowDelaySeconds = 120.f;

	// Seconds a regrown crystal takes to rise to full size. It can be harvested while it grows.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth",
		meta = (ClampMin = "0.0", Units = "s", EditCondition = "bRegrow"))
	float GrowSeconds = 4.f;

	// Size a regrown crystal starts at, as a share of its full size.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth",
		meta = (ClampMin = "0.05", ClampMax = "1.0", EditCondition = "bRegrow"))
	float GrowStartScale = 0.15f;

	// Share of the spot's first crystal's amount that a regrown crystal holds (1 = as much as the crystal the map
	// started with on that spot).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth",
		meta = (ClampMin = "0.05", ClampMax = "1.0", EditCondition = "bRegrow"))
	float RegrowAmountShare = 1.f;

	// How often one crystal spot regrows. 0 = forever.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth", meta = (ClampMin = "0", EditCondition = "bRegrow"))
	int32 MaxRegrowthsPerSlot = 0;

	// A crystal does not grow while something that came after the map started (a unit, wreck, building or field
	// defence) stands within this radius of its spot; it retries after BlockedRetrySeconds.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth",
		meta = (ClampMin = "0.0", Units = "cm", EditCondition = "bRegrow"))
	float BlockingRadius = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth",
		meta = (ClampMin = "0.5", Units = "s", EditCondition = "bRegrow"))
	float BlockedRetrySeconds = 5.f;

	// Optional effect played where a crystal starts to grow back.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth|Fx")
	TObjectPtr<UNiagaraSystem> RegrowFx = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Regrowth|Fx")
	TObjectPtr<USoundBase> RegrowSound = nullptr;
};

/** Runtime state of one crystal spot of a pool. */
struct FRadixitePoolSlotState
{
	TWeakObjectPtr<ACPPResourceMaster> Crystal;
	FTimerHandle RegrowTimer;
	FTimerHandle GrowTimer;
	FVector WorldLocation = FVector::ZeroVector;
	FRotator WorldRotation = FRotator::ZeroRotator;
	float FullScale = 1.f;
	float GrowStartTime = 0.f;
	// Amount of the crystal the spot started with (after the field bonus); regrown crystals hold a share of it.
	int32 FirstAmount = 0;
	// Actors on the spot when the pool began play (map props): they do not hold regrowth back.
	TArray<TWeakObjectPtr<AActor>> ActorsAtStart;
	int32 RegrowthCount = 0;
	bool bIsRegrowPending = false;
};

/**
 * @brief Owns the harvestable radixite crystals of a radixite crater pool (BP_RadixitePool_*).
 * One tick after BeginPlay it spawns a real resource crystal on every spot in CrystalSlots, set on the ground below the spot
 * (crater rim or landscape). When a crystal is emptied or destroyed, a new one grows back on the same spot after
 * the Regrowth settings' delay, unless a unit, wreck or building stands on the spot. The spots are written by
 * Source/Tools/RadixitePools/rp_build.py; the regrowth settings can be changed on every placed pool.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class URadixitePoolCrystalsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URadixitePoolCrystalsComponent();

	/** @brief Catch up a locally constructed crystal without asking the client to decide when its spot clears.
	 * @param Slot Latest reliable host snapshot.
	 * @param HostSeconds Estimated match time at application.
	 */
	void ApplyHostSlot(const FRTSNetPoolSlot& Slot, double HostSeconds);
	int32 GetSlotCount() const { return M_SlotStates.Num(); }
	ACPPResourceMaster* GetCrystalInSlot(const int32 SlotIndex) const;
	int32 GetRegrowthCount(const int32 SlotIndex) const;
	int32 GetFirstAmount(const int32 SlotIndex) const;
	bool GetIsRegrowPending(const int32 SlotIndex) const;
	FVector GetSlotWorldLocation(const int32 SlotIndex) const;
	const FRadixitePoolRegrowthSettings& GetRegrowthSettings() const { return M_Regrowth; }

	/** @brief Map tests only: replaces the regrowth settings (read when a crystal empties, so any time works). */
	void MapTest_SetRegrowthSettings(const FRadixitePoolRegrowthSettings& NewSettings) { M_Regrowth = NewSettings; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// The resource Blueprint spawned on every spot.
	UPROPERTY(EditAnywhere, Category = "Radixite Pool")
	TSubclassOf<ACPPResourceMaster> M_CrystalClass;

	// Crystal spots relative to the pool. Scale X is the crystal actor's scale. Written by rp_build.py.
	UPROPERTY(EditAnywhere, Category = "Radixite Pool")
	TArray<FTransform> M_CrystalSlots;

	// Set each crystal on the surface below its spot (crater rim, landscape) instead of the spot's own height.
	UPROPERTY(EditAnywhere, Category = "Radixite Pool")
	bool bM_SnapSlotsToGround = true;

	// How far a crystal is sunk into the surface it stands on.
	UPROPERTY(EditAnywhere, Category = "Radixite Pool", meta = (Units = "cm"))
	float M_GroundSink = 10.f;

	UPROPERTY(EditAnywhere, Category = "Radixite Pool")
	FRadixitePoolRegrowthSettings M_Regrowth;

	TArray<FRadixitePoolSlotState> M_SlotStates;

	friend class FRTSNetPoolRollTest;
	bool GetIsValidCrystalClass() const;
	void BeginPlay_InitSlots();
	void RememberBlockers(int32 SlotIndex);
	void InitSlotLayout(const FTransform& OwnerTransform);
	int32 GetCrystalSeed(int32 SlotIndex, int32 Generation) const;
	FString M_PoolIdentity;
	void NoteSlot(int32 SlotIndex, int32 Amount) const;
	void RemoveCrystal(int32 SlotIndex);
	FVector GetGroundedSlotLocation(const FVector& SlotLocation) const;
	ACPPResourceMaster* SpawnCrystal(const int32 SlotIndex, const bool bIsRegrowth);
	void BindCrystal(const int32 SlotIndex, ACPPResourceMaster& Crystal);

	void OnCrystalAmountChanged(const int32 SlotIndex);
	UFUNCTION()
	void OnCrystalDestroyed(AActor* DestroyedActor);

	/** @brief Starts the regrow delay of a spot whose crystal was emptied or destroyed (once per crystal). */
	void ScheduleRegrow(const int32 SlotIndex);
	void TryRegrow(const int32 SlotIndex);
	void GetActorsOnSlot(const int32 SlotIndex, TArray<AActor*>& OutActors) const;
	/** @return Whether an actor that was not on the spot when the pool began play stands on it now. */
	bool GetIsSlotBlocked(const int32 SlotIndex) const;
	void TickGrow(const int32 SlotIndex);
	void PlayRegrowFx(const FVector& Location) const;

	bool GetIsValidSlotIndex(const int32 SlotIndex) const;
	int32 GetSlotIndexOfCrystal(const AActor* Crystal) const;
};
