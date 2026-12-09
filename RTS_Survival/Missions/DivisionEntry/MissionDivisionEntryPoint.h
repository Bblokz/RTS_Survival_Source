// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementActor.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Game/RTSGameInstance/WorldMissionContext/WorldMissionEnteringDivision.h"
#include "MissionDivisionEntryPoint.generated.h"

class UEnemyDivisionArmySpawner;

/** What an entering division does once its units stand at the entry point. */
UENUM(BlueprintType)
enum class EMissionDivisionEntryOrders : uint8
{
	// Attack-move in formation along the waypoints; at the last one the units join the enemy AI's direct control.
	AttackMoveAlongWaypoints UMETA(DisplayName = "Attack Move Along Waypoints"),
	// Join the enemy AI's direct control at once; its decision tree decides what they do.
	EnemyAIControl UMETA(DisplayName = "Enemy AI Control"),
	// Stay at the entry point and fight what comes in range.
	HoldAtEntry UMETA(DisplayName = "Hold At Entry")
};

// Fires once per entering division when its units have spawned (0 and null when none could). The spawner keeps
// tracking the division's units, so the director can tell later whether the division was destroyed.
DECLARE_DELEGATE_TwoParams(FOnMissionDivisionEntryFinished, int32 /*SpawnedUnitCount*/,
                           UEnemyDivisionArmySpawner* /*ArmySpawner*/);

/** One division handed to an entry point before the enemy AI was ready. */
struct FMissionDivisionQueuedEntry
{
	FWorldMissionEnteringDivision Division;
	FOnMissionDivisionEntryFinished OnFinished;
};

/**
 * @brief A place on a mission map where enemy world divisions enter (a map edge, a rail line). Place one or more; the
 * mission manager's division entry director hands each arriving division to one of them, round robin by EntryOrder.
 * The division's units spawn in rings around this actor and then follow Orders (by default attack-move along the
 * Waypoints, which are local to this actor and edited with the 3D widget).
 */
UCLASS()
class RTS_SURVIVAL_API AMissionDivisionEntryPoint : public AEnemyPlacementActor
{
	GENERATED_BODY()

public:
	AMissionDivisionEntryPoint();

	/**
	 * @brief Spawns the division here and sends it on; waits for the enemy AI first when it is not ready yet.
	 * @param Division The division's units from the world map (or a test division).
	 * @param OnFinished Called once when every unit answered, with the number that spawned.
	 */
	void BeginDivisionEntry(const FWorldMissionEnteringDivision& Division, FOnMissionDivisionEntryFinished OnFinished);

	/** @return EntryLabel, or the actor label when that is empty. */
	FText GetEntryLabelOrName() const;

	int32 GetEntryOrder() const { return EntryOrder; }

	virtual FColor GetPlacementColor() const override;
	virtual FString GetConfigurationProblem() const override;

	// Shown on the division timer: where the division comes in ("Reichstag", "East rail line").
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Division Entry")
	FText EntryLabel;

	// Entry points are used in this order (lowest first), round robin, when divisions arrive one after another.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Division Entry")
	int32 EntryOrder = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Division Entry")
	EMissionDivisionEntryOrders Orders = EMissionDivisionEntryOrders::AttackMoveAlongWaypoints;

	// Local to this actor. The division attack-moves through them in order; the last one is where it hands over to
	// the enemy AI. Empty with AttackMoveAlongWaypoints: the units join the enemy AI's direct control at once.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Division Entry", meta = (MakeEditWidget = "true"))
	TArray<FVector> Waypoints;

	// Ring spacing of the spawned units around this actor; tanks need room. Matches the field-map army spawner.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Division Entry", meta = (ClampMin = "0.5"))
	float UnitSpacingMultiplier = 2.f;

	// Units per formation row while attack-moving.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Division Entry", meta = (ClampMin = "1"))
	int32 MaxFormationWidth = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Division Entry")
	FAttackMoveWaveSettings AttackMoveSettings;

	// What one truck of an entering supply convoy spawns as (the world map only counts a convoy's trucks).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Division Entry")
	FEnemyPlacementUnit ConvoyTruck;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FString GetPlacementKindName() const override;
	virtual void BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const override;
	virtual void OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty) override;
	virtual void OnEnemyAINeverReady() override;

private:
	// Divisions handed over before the enemy AI was ready; started once it is.
	TArray<FMissionDivisionQueuedEntry> M_QueuedEntries;

	// One spawner per entering division: a spawner runs once.
	UPROPERTY()
	TArray<TObjectPtr<UEnemyDivisionArmySpawner>> M_ArmySpawners;

	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController;

	bool bM_IsEnemyAIReady = false;
	bool bM_HasEnemyAIFailed = false;

	bool GetIsValidEnemyController() const;
	void StartQueuedEntries();
	void StartDivisionEntry(const FMissionDivisionQueuedEntry& Entry);
	UEnemyDivisionArmySpawner* CreateArmySpawner();
	void HandleArmySpawned(TWeakObjectPtr<UEnemyDivisionArmySpawner> WeakSpawner,
	                       FOnMissionDivisionEntryFinished OnFinished);
	void SendArmyOn(const TArray<AActor*>& Units);
	void AttackMoveAlongWaypoints(const TArray<AActor*>& Units);
	void HandToEnemyAIControl(const TArray<AActor*>& Units);
	FRotator GetFinalWaypointDirection(const TArray<FVector>& WorldWaypoints) const;
};
