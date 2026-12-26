// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawnerTypes.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementActor.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#include "EnemyBattalionMuster.generated.h"

class AEnemyBattalionMuster;
class AEnemyController;
class UEnemyBattalionMusterData;
class UTexture2D;
struct FTrainingOption;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEnemyBattalionLaunched, AEnemyBattalionMuster*, Muster,
                                             const TArray<AActor*>&, Units);

/** One unit on its way to, or standing at, the muster. */
USTRUCT()
struct FEnemyBattalionMusterUnit
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Unit = nullptr;

	int32 SlotIndex = INDEX_NONE;
};

/** The battalion's formation at the muster point and how it attacks once full. */
USTRUCT(BlueprintType)
struct FEnemyBattalionMusterFormation
{
	GENERATED_BODY()

	// Units side by side in one muster row; rows are added behind the first one.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Muster", meta = (ClampMin = "1", ClampMax = "10"))
	int32 UnitsPerRow = 4;

	// Distance between two muster slots (heavy tanks are 7 - 9 m long).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Muster", meta = (ClampMin = "300.0", Units = "cm"))
	float SlotSpacing = 1300.f;

	// World yaw the battalion faces at the muster (the front row is on this side of MusterPoint).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Muster")
	float FacingYaw = 0.f;

	// A unit within this distance of its slot counts as arrived.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Muster", meta = (ClampMin = "100.0", Units = "cm"))
	float ArrivalRadius = 900.f;
};

/**
 * @brief Placed on a mission map: once started (StartAllBattalionMusters, e.g. by the Berlin alarm) it adds one unit
 * every SecondsPerAddedUnit at the SpawnPoints; each drives along the ApproachWaypoints to its slot in a formation
 * around MusterPoint and waits there. When MaxUnits living units are gathered (and have arrived, or
 * MaxWaitForArrivalsSeconds passed) the whole battalion attack-moves to the player HQ, shown on the minimap. The next
 * battalion gathers once that one is destroyed, more slowly (MusterData: Next Battalion). Living units count, so losses
 * at the muster are replaced first. Nothing new comes once MusterOnlyWhileAlive is destroyed; units already gathered
 * then stay where they stand.
 * @note MusterData: set the data asset (per difficulty pace, unit types and battalion size) on the placed actor.
 */
UCLASS(Blueprintable)
class AEnemyBattalionMuster : public AEnemyPlacementActor
{
	GENERATED_BODY()
	friend class FCoopEnemyPolicy;
	friend struct FCoopSourceStopTestAccess;
	friend struct FCoopVehicleRescue;
	friend class UBattalionTestSubsystem;
public:
	AEnemyBattalionMuster();

	/** @brief Starts the countdown to the first unit (FirstUnitDelaySeconds); does nothing while running or stopped for good. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Battalion Muster")
	void StartMuster();

	/** @brief No new unit is added; gathered units stay at the muster, launched battalions keep attacking. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Battalion Muster")
	void StopMuster();

	/**
	 * @brief StartMuster on every battalion muster in the world.
	 * @param WorldContextObject Any object in the mission world.
	 * @return Musters started now.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Battalion Muster",
		meta = (WorldContext = "WorldContextObject"))
	static int32 StartAllBattalionMusters(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Battalion Muster")
	bool GetIsMusterRunning() const { return bM_IsRunning; }

	// Living units gathering now (driving to the muster or standing there); launched battalions excluded.
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Battalion Muster")
	int32 GetMusteringUnitCount() const;

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Battalion Muster")
	int32 GetLaunchedBattalionCount() const { return M_LaunchedBattalionCount; }

	// Every battalion that left the muster for the player HQ.
	UPROPERTY(BlueprintAssignable, Category = "Battalion Muster")
	FOnEnemyBattalionLaunched OnBattalionLaunched;

	virtual FColor GetPlacementColor() const override;
	virtual FString GetConfigurationProblem() const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FString GetPlacementKindName() const override;
	virtual FName GetPlacementId() const override { return MusterId; }
	virtual UTexture2D* GetEditorSpriteTexture() const override;
	virtual void BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const override;
	virtual void OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty) override;
	virtual void OnEnemyAINeverReady() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster")
	FName MusterId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster")
	TObjectPtr<UEnemyBattalionMusterData> MusterData = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster")
	bool bStartOnBeginPlay = false;

	// Units are added only while this actor stands (Berlin: the Reichstag factory); empty = always.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster")
	TObjectPtr<AActor> MusterOnlyWhileAlive = nullptr;

	// Where added units appear (relative to the actor; drag the diamonds). Used in turn.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster|Points", meta = (MakeEditWidget = "true"))
	TArray<FVector> SpawnPoints = {FVector::ZeroVector};

	// Optional path from the spawn points to the muster, in order (long legs are split for the navmesh search limit).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster|Points", meta = (MakeEditWidget = "true"))
	TArray<FVector> ApproachWaypoints;

	// Centre of the muster formation.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster|Points", meta = (MakeEditWidget = "true"))
	FVector MusterPoint = FVector(10000.f, 0.f, 0.f);

	// Fixed points the battalion drives first when it attacks (the way out of the muster); then legs to the HQ.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster|Points", meta = (MakeEditWidget = "true"))
	TArray<FVector> AttackLeadInPoints;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster")
	FEnemyBattalionMusterFormation Formation;

	// Formation of the attack; MaxFormationWidth units side by side.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster|Attack")
	FEnemyWaveSpawnerFormation AttackFormation;

	// How the attacking battalion helps its units in combat; MaxStragglerWaitSeconds keeps it from waiting forever.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster|Attack")
	FAttackMoveWaveSettings AttackCombatSupport;

	// The attacking battalion's group marker (only once it leaves the muster).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion Muster|Minimap")
	FEnemyWaveSpawnerMinimapSettings Minimap;

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UTexture2D> M_MusterSprite = nullptr;
#endif

	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController = nullptr;

	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;

	// MusterOnlyWhileAlive as it was at BeginPlay; a destroyed owner ends the muster for good.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Owner = nullptr;
	bool bM_HasOwner = false;

	UPROPERTY()
	TArray<FEnemyBattalionMusterUnit> M_MusteringUnits;

	UPROPERTY()
	TArray<FEnemyWaveSpawnerMinimapMarker> M_MinimapMarkers;

	// The attacking battalion; the next one gathers once these are all dead.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_AttackingUnits;

	FTimerHandle M_NextBattalionTimerHandle;
	FTimerHandle M_AddUnitTimerHandle;
	FTimerHandle M_LaunchCheckTimerHandle;
	FTimerHandle M_MinimapTimerHandle;

	// World seconds at which the battalion was first full; -1 while not full.
	double M_FullSinceSeconds = -1.0;

	// World seconds of the last attack.
	double M_LaunchedAtSeconds = 0.0;
	// Most units that stood together in the battalion gathering now.
	int32 M_MostGathered = 0;
	// Set for good once one battalion was destroyed: the later ones gather more slowly.
	bool bM_HasLostBattalion = false;

	int32 M_PendingSpawns = 0;
	int32 M_NextSpawnPointIndex = 0;
	int32 M_SpawnedUnitCount = 0;
	int32 M_LaunchedBattalionCount = 0;
	int32 M_NextMarkerIndex = 0;
	bool bM_IsRunning = false;
	bool bM_IsStoppedForGood = false;

	bool GetIsValidMusterData() const;
	bool GetIsValidEnemyController() const;
	bool GetIsOwnerAlive() const;
	int32 GetMaxUnits() const;

	// ----- Adding units -----
	void StartAddUnitTimer();
	void OnAddUnitTimer();
	/** @brief A battalion that is shot to pieces before it ever attacks was destroyed too. */
	void CheckLostAtMuster();
	void TryAddUnit();
	bool TryPickUnitOption(FTrainingOption& OutOption) const;
	FVector GetNextSpawnLocation();
	void OnUnitSpawned(AActor* SpawnedUnit);
	void OnUnitFailedToSpawn(const FTrainingOption& Option);
	void PruneMusteringUnits();
	int32 GetFreeSlotIndex() const;
	FVector GetSlotLocation(const int32 SlotIndex) const;
	TArray<FVector> BuildApproachRoute(const FVector& From, const FVector& SlotLocation) const;
	void SendUnitToSlot(AActor* Unit, const int32 SlotIndex) const;

	// ----- Launch -----
	void EnsureLaunchCheckTimer();
	void CheckLaunch();
	bool GetHaveAllUnitsArrived() const;
	void LaunchBattalion(const bool bOnlyArrivedUnits);
	bool GetHasUnitArrived(const FEnemyBattalionMusterUnit& MusterUnit) const;

	// ----- Next battalion -----
	void WaitForBattalionLoss(const TArray<AActor*>& Units);
	void CheckBattalionLoss();

	// ----- Minimap -----
	void AddMinimapMarker(const TArray<AActor*>& Units, const FVector& FirstTarget);
	void EnsureMinimapTimer();
	void UpdateMinimapMarkers();
	void RemoveAllMinimapMarkers();

	void StopTimers();
};
