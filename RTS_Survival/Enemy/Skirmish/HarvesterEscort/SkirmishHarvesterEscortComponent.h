// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "SkirmishHarvesterEscortComponent.generated.h"

class AEnemyAirDrop;
class ASkirmishEnemyController;
class USkirmishHarvesterEscortData;

namespace SkirmishHarvesterEscort
{
	// On an escort vehicle while it guards a harvester: the enemy AI's unit pools, direct control and retreats leave it
	// alone (FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools).
	RTS_SURVIVAL_API extern const FName EscortTag;
}

/** One harvester of the skirmish AI and the vehicle that guards it. */
USTRUCT()
struct FSkirmishHarvesterEscortPair
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Harvester;

	UPROPERTY()
	TWeakObjectPtr<AActor> Escort;

	// The air drop bringing this harvester's escort; set while its transport is on the way.
	UPROPERTY()
	TWeakObjectPtr<AEnemyAirDrop> PendingDrop;

	// World time from which a new escort may be requested (after the last one was lost).
	double NextDropTime = 0.0;

	// Where the harvester stood when the escort was last sent after it.
	FVector LastOrderHarvesterLocation = FVector::ZeroVector;
	bool bHasFollowOrder = false;
	// Which side of the harvester the escort keeps to (+1 right, -1 left), so it does not cross over every order.
	float Side = 1.f;
};

/**
 * @brief On ASkirmishEnemyController (Soviet side only): every harvester of the AI player gets one small escort
 * vehicle, dropped by a cargo transport next to it, that follows the harvester and fights what comes near it.
 * The vehicle is one of the difficulty's options in USkirmishHarvesterEscortData (DA_SkirmishHarvesterEscorts).
 * - A lost escort is replaced after the asset's re-drop delay.
 * - When its harvester is lost the escort guards another harvester without one, or else joins the AI's army.
 * - Escorts carry SkirmishHarvesterEscort::EscortTag, so the AI's attack groups and retreats do not take them.
 * The Strike Division (German) side has no escort list and gets none.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API USkirmishHarvesterEscortComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USkirmishHarvesterEscortComponent();

	int32 GetDropsStarted() const { return M_DropsStarted; }
	int32 GetEscortsDelivered() const { return M_EscortsDelivered; }
	int32 GetEscortsReleased() const { return M_EscortsReleased; }
	const TArray<FSkirmishHarvesterEscortPair>& GetPairs() const { return M_Pairs; }

	/** @return The escort guarding this harvester, or null. */
	AActor* GetEscortOfHarvester(const AActor* Harvester) const;

	/** @return The loaded tuning asset, or null when it is missing. */
	const USkirmishHarvesterEscortData* GetEscortData() const;

#if RTS_WITH_MAP_TESTS
	/** Test only: overrides the asset's re-drop delay (seconds). */
	void SetTestRedropDelay(const float Seconds) { M_TestRedropDelay = Seconds; }
	/**
	 * Test only: no escort drop starts. A suite that counts drop aircraft of another system (the air drop field) sets it:
	 * the escort's PE-8 is the same class and flies from the base out over the field's pad.
	 */
	void SetTestDropsDisabled(const bool bDisabled) { bM_TestDropsDisabled = bDisabled; }
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// The escort lists and guard tuning; DA_SkirmishHarvesterEscorts unless a map's controller points elsewhere.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvester Escort")
	TSoftObjectPtr<USkirmishHarvesterEscortData> EscortData;

private:
	UPROPERTY()
	TArray<FSkirmishHarvesterEscortPair> M_Pairs;

	UPROPERTY()
	TObjectPtr<USkirmishHarvesterEscortData> M_LoadedData;

	FTimerHandle M_ThinkTimer;
	int32 M_DropsStarted = 0;
	int32 M_EscortsDelivered = 0;
	int32 M_EscortsReleased = 0;
	bool bM_HasReportedNoOptions = false;
#if RTS_WITH_MAP_TESTS
	float M_TestRedropDelay = -1.f;
	bool bM_TestDropsDisabled = false;
#endif

	void Think();
	bool GetIsEscortSideActive() const;
	int32 GetControlledPlayer() const;
	void FindNewHarvesters(int32 Player);
	void PruneLostUnits();
	void RequestEscortDrop(FSkirmishHarvesterEscortPair& Pair, int32 Player);
	bool TryPickEscortVehicle(ERTSGameDifficulty Difficulty, uint8& OutSubtype);
	FVector GetDropLocation(const AActor& Harvester) const;
	void GuardHarvester(FSkirmishHarvesterEscortPair& Pair) const;
	FVector GetGuardPoint(const AActor& Harvester, float Side) const;
	bool TryProjectToNavigation(const FVector& Point, FVector& OutPoint) const;
	float GetRedropDelay() const;

	void AssignEscort(FSkirmishHarvesterEscortPair& Pair, AActor* Escort);
	/** Gives a freed escort to a harvester without one, or hands it to the AI's army. */
	void ReassignOrReleaseEscort(AActor* Escort);

	void OnEscortDelivered(AEnemyAirDrop* AirDrop, AActor* Unit);
	UFUNCTION()
	void OnEscortDropFinished(AEnemyAirDrop* AirDrop);
};
