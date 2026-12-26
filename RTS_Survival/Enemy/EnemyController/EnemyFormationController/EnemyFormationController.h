// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Enemy/Formation/FormationData.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "EnemyFormationController.generated.h"


class AEnemyController;
class ATankMaster;
class ASquadController;
class UEnemyDirectControlComponent;
class UNavigationSystemV1;
class URTSGameInstance;

#if !UE_BUILD_SHIPPING || RTS_WITH_MAP_TESTS
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnFormationUnitReachedWaypointForTest, AActor* /*UnitActor*/,
                                       const FVector& /*WaypointDestination*/, int32 /*FormationID*/);
#endif

// Hash TWeakInterfacePtr<ICommands> by its underlying UObject*
// Used for matching the radius of the unit with the icommand interface.
FORCEINLINE uint32 GetTypeHash(const TWeakInterfacePtr<ICommands>& WeakPtr)
{
	return ::GetTypeHash(WeakPtr.GetObject());
}

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
enum class EEnemyAIShippingFormationKind : uint8
{
	Unknown,
	Move,
	AttackMove,
	RandomPatrolWithAttackMove
};

enum class EEnemyAIShippingFormationEndReason : uint8
{
	None,
	FinalDestination,
	ExplicitRemoval,
	UnitsRemoved,
	InvalidUnits,
	MissingWaypoints
};

/**
 * @brief Value-only history used by the isolated Shipping target to verify formation progress across GC.
 */
struct FEnemyAIShippingFormationProgress
{
	int32 FormationID = INDEX_NONE;
	EEnemyAIShippingFormationKind FormationKind = EEnemyAIShippingFormationKind::Unknown;
	EEnemyAIShippingFormationEndReason EndReason = EEnemyAIShippingFormationEndReason::None;
	int32 InitialSquadCount = 0;
	int32 InitialTankCount = 0;
	int32 InitialUnitCount = 0;
	int32 CurrentUnitCount = 0;
	int32 InitialWaypointCount = 0;
	int32 PatrolPointCount = 0;
	int32 CurrentWaypointIndex = INDEX_NONE;
	int32 CurrentPatrolPointIndex = INDEX_NONE;
	int32 UnitWaypointArrivalCount = 0;
	int32 FormationWaypointAdvanceCount = 0;
	int32 FinalDestinationReachedCount = 0;
	int32 PatrolPointArrivalCount = 0;
	int32 PatrolGuardIterationCount = 0;
	int32 PatrolPointAdvanceCount = 0;
	int32 CombatHoldCount = 0;
	int32 CombatTimeoutAdvanceCount = 0;
	int32 MovementErrorCount = 0;
	FVector FirstDestination = FVector::ZeroVector;
	FVector FinalDestination = FVector::ZeroVector;
	bool bIsActive = false;
	bool bReachedFinalDestination = false;
};
#endif

/**
 * @brief Owns formation movement state for enemy units and advances it from movement callbacks and periodic checks.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UEnemyFormationController : public UActorComponent
{
	GENERATED_BODY()
	
	// to refund units.
	friend struct FFormationData;

public:
	// Sets default values for this component's properties
	UEnemyFormationController();

	void InitFormationController(AEnemyController* EnemyController);


	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void MoveFormationToLocation(
		TArray<ASquadController*> SquadControllers,
		TArray<ATankMaster*> TankMasters,
		const TArray<FVector>& Waypoints,
		const FRotator& FinalWaypointDirection,
		int32 MaxFormationWidth = 2,
		const float FormationOffsetMlt = 1.f,
		const FVector& AverageSpawnLocation = FVector::ZeroVector);

	/**
	 * @brief Starts a formation using attack move logic so combat-ready units can assist each other en route.
	 * @param SquadControllers Squads that will be moved in formation.
	 * @param TankMasters Tanks that will be moved in formation.
	 * @param Waypoints Waypoints for the formation to move through.
	 * @param FinalWaypointDirection Desired facing direction at the final waypoint.
	 * @param MaxFormationWidth Maximum number of units per row in the formation.
	 * @param FormationOffsetMlt Multiplier applied to the formation spacing offsets.
	 * @param AttackMoveSettings Settings that control combat waiting and help offsets.
	 */
	void MoveAttackMoveFormationToLocation(
		TArray<ASquadController*> SquadControllers,
		TArray<ATankMaster*> TankMasters,
		const TArray<FVector>& Waypoints,
		const FRotator& FinalWaypointDirection,
		int32 MaxFormationWidth,
		const float FormationOffsetMlt,
		const FAttackMoveWaveSettings& AttackMoveSettings,
		const FVector& AverageSpawnLocation = FVector::ZeroVector);

	void MoveRandomPatrolWithAttackMoveFormation(
		TArray<ASquadController*> SquadControllers,
		TArray<ATankMaster*> TankMasters,
		const TArray<FVector>& PatrolPoints,
		const int32 OverrideFirstPatrolPointIndex,
		const int32 AmountIterationsAtPatrolPoint,
		const float GuardTimePerPatrolPointIteration,
		const float GuardSphereRadius,
		int32 MaxFormationWidth,
		const float FormationOffsetMlt,
		const FAttackMoveWaveSettings& AttackMoveSettings,
		const FVector& AverageSpawnLocation = FVector::ZeroVector);

	void DebugAllActiveFormations() const;
	void GetActiveFormationData(TArray<FFormationData>& OutFormationData) const;
	/**
	 * @brief Lists the members of every attack-move and random patrol formation, squad controllers and tanks.
	 * @param OutUnits Living members are added here.
	 */
	void GetAttackAndPatrolUnits(TArray<AActor*>& OutUnits) const;
	void RemoveActiveFormationsByID(const TArray<int32>& FormationIDs);
	// Checks if the provided units are active in any formations and if so removes them. also removes the formaiton
	// if the formation becomes empty because of this. Returns the array of units that needed removal.
	TArray<AActor*> RemoveUnitsFromAnyFormation(const TArray<ASquadController*>& SquadControllers,
	                                            const TArray<ATankMaster*>& TankMasters);

	// True while the unit walks to its formation waypoint. A queued ability must not run then: the formation reads
	// the unit going idle afterwards as reaching the waypoint.
	bool GetIsUnitMovingToFormationWaypoint(const AActor* UnitActor) const;

	// Formation units must stay free to follow the formation, e.g. never lock themselves in place.
	bool GetIsUnitInActiveFormation(const AActor* UnitActor) const;

	// True while the unit's formation still has a later waypoint: a unit standing idle then waits for the others.
	bool GetHasFormationMoreWaypoints(const AActor* UnitActor) const;

	/**
	 * @brief Lets a mission answer an alarm with its patrols: each random patrol formation holding one of these units
	 * attack-moves to the location and later returns to its patrol loop. A formation already converging is re-targeted.
	 * @param Units Squad controllers and vehicles; only random patrol formations holding one of them are sent.
	 * @param ConvergeLocation Where the formations attack-move to.
	 * @param CombatSecondsBeforeReturn Seconds after a formation first fights before it breaks off and returns.
	 * @param CombatCheckDelaySeconds Seconds after the order before combat or arrival can start the return.
	 * @return How many of Units are in a formation that was sent.
	 */
	int32 ConvergePatrolFormationsOnLocation(
		const TArray<AActor*>& Units,
		const FVector& ConvergeLocation,
		const float CombatSecondsBeforeReturn,
		const float CombatCheckDelaySeconds = 0.f);

	/**
	 * @brief Game modes whose waves must fight whatever they meet on the way (survival) send attack-move formation
	 * units to their waypoints with unit attack-move orders instead of plain moves. Off by default (campaign).
	 */
	void SetUseUnitAttackMoveOrders(const bool bUseUnitAttackMoveOrders)
	{
		bM_UseUnitAttackMoveOrders = bUseUnitAttackMoveOrders;
	}

#if !UE_BUILD_SHIPPING || RTS_WITH_MAP_TESTS
	// Test hook: a formation unit counted as having reached its waypoint, with the spot it was sent to.
	FOnFormationUnitReachedWaypointForTest OnFormationUnitReachedWaypointForTest;
#endif

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	TArray<FEnemyAIShippingFormationProgress> ShippingTest_GetFormationProgressHistory() const;
	TArray<int32> ShippingTest_GetActiveFormationIDs() const;
	bool ShippingTest_GetFormationProgressByID(
		const int32 FormationID,
		FEnemyAIShippingFormationProgress& OutProgress) const;
#endif

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FCoopEnemyPolicy;
	bool bM_DeferWaveStart = false;
	TOptional<int32> M_StartingWave;
	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController = nullptr;
	bool EnsureEnemyControllerIsValid();
	void CacheGenerationSeedFromGameInstance();
	int32 GetSeededIndex(const int32 OptionCount, const int32 DecisionSalt = 0) const;
	float GetSeededFloatInRange(const float MinValue, const float MaxValue, const int32 DecisionSalt = 0) const;


	TMap<int32, FFormationData> M_ActiveFormations;

	// See SetUseUnitAttackMoveOrders: attack-move formations then order unit attack moves between waypoints.
	// A patrol formation converging on an alarm always uses unit attack moves, whatever this flag says.
	bool bM_UseUnitAttackMoveOrders = false;
	bool GetShouldUseUnitAttackMove(const int32 FormationID) const;

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	mutable TMap<int32, FEnemyAIShippingFormationProgress> M_ShippingTest_FormationProgressByID;

	void ShippingTest_RecordFormationCreated(const FFormationData& Formation) const;
	void ShippingTest_UpdateFormationState(const FFormationData& Formation) const;
	void ShippingTest_MarkFormationInactive(
		const int32 FormationID,
		const EEnemyAIShippingFormationEndReason EndReason) const;
	void ShippingTest_RecordUnitWaypointArrival(const int32 FormationID) const;
	void ShippingTest_RecordFormationWaypointAdvance(const FFormationData& Formation) const;
	void ShippingTest_RecordFinalDestination(const FFormationData& Formation) const;
	void ShippingTest_RecordPatrolPointArrival(const FFormationData& Formation) const;
	void ShippingTest_RecordPatrolGuardIteration(const FFormationData& Formation) const;
	void ShippingTest_RecordPatrolPointAdvance(const FFormationData& Formation) const;
	void ShippingTest_RecordCombatDecision(
		const FFormationData& Formation,
		const bool bHasCombatUnits,
		const bool bCanAdvance) const;
	void ShippingTest_RecordMovementErrorForUnit(const TWeakInterfacePtr<ICommands>& Unit) const;
	void ShippingTest_PruneFormationProgressHistory() const;
#endif

	/**
	 * @brief Check if formations are still going.
	 * IF a unit is found to be idle; teleport it and order it to move to the same point again.
	 */
	void CheckFormations();

	void UpdateFormationUnitMovementProgress(
		FFormationData& Formation,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection,
		UNavigationSystemV1* NavSys);

	void UpdateFormationUnitStuckState(
		FFormationUnitData& FormationUnit,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection,
		UNavigationSystemV1* NavSys);

	FVector GetFormationUnitRawWaypointLocation(
		const FFormationUnitData& FormationUnit,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection) const;

	bool GetHasUnitMovedEnough(
		const float DistanceMovedSquared) const;

	bool TryTeleportStuckFormationUnit(
		FFormationUnitData& FormationUnit,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection,
		UNavigationSystemV1* NavSys) const;

	FVector GetTpLocationTowardsWayPoint(
		const FVector& UnitLocation,
		const FVector& WaypointLocation,
		const float TeleportAngleDegrees, const float TpDistance) const;

	FVector GetTpLocationToSide(
		const bool bLeftSide,
		const FVector& UnitLocation,
		const float SideOffsetDistance, const int32 Index, const FRotator& UnitRotation) const;

	void DebugFormationUnitStillMoving(
		const FFormationUnitData& FormationUnit,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection,
		const float DistanceMovedSquared) const;

	void DebugFormationUnitJustTeleported(
		const FFormationUnitData& FormationUnit,
		const FVector& WaypointLocation);
	void DebugFormationUnitJustTeleported_AndFailed(
		const FFormationUnitData& FormationUnit,
		const FVector& WaypointLocation);

	void HandleFormationIdleUnits(
		FFormationData& Formation,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection);

	bool TryPushPastIntermediateWaypoint(FFormationData& Formation);

	void HandleAttackMoveFormation(
		FFormationData& Formation,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection);
	// A formation waits for every unit at each waypoint; when that takes long, logs which units it waits on (throttled).
	/**
	 * @brief Opt-in (AttackMoveSettings.MaxStragglerWaitSeconds): after that long at a waypoint with at least half
	 * the formation there, the missing units that are not fighting leave the formation so the rest go on.
	 * @param Formation The waiting attack-move formation.
	 * @return True when units were dropped.
	 */
	bool TryDropAttackMoveStragglers(FFormationData& Formation);

	// Stragglers dropped by TryDropAttackMoveStragglers become their own attack-move group on the rest of the route;
	// started after CheckFormations' loop.
	void StartPendingStragglerGroups();

	struct FPendingStragglerGroup
	{
		TArray<TWeakObjectPtr<AActor>> Units;
		TArray<FVector> Waypoints;
		FRotator FinalWaypointDirection = FRotator::ZeroRotator;
		FAttackMoveWaveSettings AttackMoveSettings;
	};
	TArray<FPendingStragglerGroup> M_PendingStragglerGroups;

	void LogAttackMoveFormationWaiting(FFormationData& Formation) const;
	void HandleRandomPatrolWithAttackMoveFormation(FFormationData& Formation);
	bool GetCanRandomPatrolGuardIterationExecute(
		const FFormationData& Formation,
		const float CurrentTimeSeconds) const;
	void ExecuteRandomPatrolGuardIteration(FFormationData& Formation);
	void TryMoveFormationUnitToRandomGuardLocation(
		FFormationData& Formation,
		FFormationUnitData& FormationUnit,
		UNavigationSystemV1* NavSys);
	void TryAdvanceRandomPatrolFormation(FFormationData& Formation);
	// Makes PatrolPointIndex the current patrol point (guarding starts over) and moves every unit there.
	void MoveRandomPatrolFormationToPatrolPoint(FFormationData& Formation, const int32 PatrolPointIndex);
	int32 GetRandomNextPatrolPointIndex(const FFormationData& Formation) const;

	// ----- Alarm convergence (random patrol formations, see ConvergePatrolFormationsOnLocation) -----
	int32 GetCountOfFormationUnitsIn(const FFormationData& Formation, const TSet<const AActor*>& Units) const;
	void StartAlarmConvergeForFormation(
		FFormationData& Formation,
		const FVector& ConvergeLocation,
		const float CombatSecondsBeforeReturn,
		const float CombatCheckDelaySeconds);
	void HandleAlarmConvergeFormation(FFormationData& Formation);

	/**
	 * @brief Latches the first combat and the full arrival, so a formation that fought en route or found nobody does
	 * not stay at the alarm location forever.
	 * @param Formation A converging formation; its convergence timers are updated.
	 * @param CurrentTimeSeconds World time of this check.
	 * @return True when the formation should break off and return to its patrol loop now.
	 */
	bool UpdateAlarmConvergeTimers(FFormationData& Formation, const float CurrentTimeSeconds) const;
	void ReturnAlarmConvergeFormationToPatrol(FFormationData& Formation);
	bool GetIsAnyFormationUnitInCombat(const FFormationData& Formation) const;
	int32 GetClosestPatrolPointIndex(const FFormationData& Formation) const;
	bool GetFormationAverageLocation(const FFormationData& Formation, FVector& OutAverageLocation) const;
	// Interrupting a unit mid-move: the old idle callback would otherwise also fire next to the new one.
	void UnbindFormationUnitMovementCallback(FFormationUnitData& FormationUnit) const;
	void MoveAllFormationUnitsToWaypoint(
		FFormationData& Formation,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection);
	FRotator GetRandomPatrolDirectionForPoint(const FFormationData& Formation, const int32 PatrolPointIndex) const;
	int32 GetInitialPatrolPointIndex(const TArray<FVector>& PatrolPoints, const int32 OverrideFirstPatrolPointIndex,
	                                 const int32 FormationID) const;

	bool GetDoAllFormationUnitsReachedWaypoint(const FFormationData& Formation) const;
	bool GetIsFormationUnitInCombat(const FFormationUnitData& FormationUnit) const;
	float GetFormationUnitInnerRadius(const FFormationUnitData& FormationUnit) const;
	const FFormationUnitData* FindClosestCombatUnit(
		const FFormationUnitData& UnitToAssist,
		const TArray<const FFormationUnitData*>& CombatUnits) const;
	void IssueAttackMoveHelpOrders(
		const FFormationData& Formation,
		const TArray<const FFormationUnitData*>& CombatUnits) const;
	void IssueAttackMoveHelpOrderForUnit(
		const FFormationData& Formation,
		const FFormationUnitData& UnitData,
		const TArray<const FFormationUnitData*>& CombatUnits,
		UNavigationSystemV1* NavSys,
		const float DebugTextDuration) const;
	bool TryGetAttackMoveHelpLocation(
		const FAttackMoveWaveSettings& AttackMoveSettings,
		const FVector& CombatUnitLocation,
		const float UnitInnerRadius,
		UNavigationSystemV1* NavSys,
		FVector& OutProjectedLocation) const;
	void DebugAttackMoveHelpProjection(
		const FVector& CandidateLocation,
		const FVector& ProjectedLocation,
		const bool bProjectionSuccess,
		const float DebugSphereRadius,
		const int32 DebugSphereSegments,
		const float DebugSphereDurationSeconds) const;
	bool GetCanAttackMoveFormationAdvance(
		FFormationData& Formation,
		const float CurrentTimeSeconds,
		bool& bOutHasCombatUnits,
		TArray<const FFormationUnitData*>& OutCombatUnits);

	// To continuously check if the formations are still going.
	FTimerHandle M_FormationCheckTimerHandle;

	void InitWaypointsAndDirections(FFormationData& OutFormationData, const FRotator& FinalWaypointDirection,
	                                const TArray<FVector>& Waypoints) const;

	void SaveNewFormation(const FFormationData& NewFormation);

	void OnInvalidTankForFormation(const bool bHasReachedNext) const;
	void OnInvalidSquadForFormation(const bool bHasReachedNext) const;

	int32 M_LastUsedFormationID = -1;
	int32 M_CachedGenerationSeed = 0;
	mutable int32 M_SeedDecisionCounter = 0;

	int32 GenerateUniqueFormationID()
	{
		return ++M_LastUsedFormationID;
	}

	FVector ProjectLocationOnNavMesh(const FVector& Location, const float Radius,
	                                 const bool bProjectInZDirection) const;

	float ExtractFormationRadiusForUnit(const TObjectPtr<AActor>& FormationUnit) const;

	bool EnsureFormationRequestIsValid(const TArray<ASquadController*>& SquadControllers,
	                                   const TArray<ATankMaster*>& TankMasters,
	                                   int32& OutMaxFormationWidth) const;

	/**
	 * @brief Calculates the unit's next destination in the formation and projects it to navmesh. Issues order to the
	 * unit to move.
	 * @param FormationUnit The unit of the formation to move.
	 * @param WaypointLocation The point to move the formation to. 
	 * @param WaypointDirection The direction from the active point to the next point.
	 * @param FormationID The ID that identifies the formation.
	 * @post The unit has received the move to order to the projected waypoint location for this unit's offset in the formation
	 * the unit is set to not have reached destination.
	 */
	void MoveUnitToWayPoint(FFormationUnitData& FormationUnit,
	                        const FVector& WaypointLocation,
	                        const FRotator& WaypointDirection, const int32 FormationID);

	void OnUnitMovementError(
		TWeakInterfacePtr<ICommands> Unit,
		ECommandQueueError Error) const;

	void OnUnitReachedFWaypoint(
		TWeakInterfacePtr<ICommands> Unit,
		const int32 FormationID);

	/** 
	 * Find the live formation in the map. 
	 * @param FormationID – the key 
	 * @param OutFormation – will be set to point *inside* M_ActiveFormations if found 
	 * @return true if found, false (and reports an error) otherwise 
	 */
	bool GetFormationDataForIDChecked(
		int32 FormationID,
		FFormationData*& OutFormation);

	/** 
	 * Find the live unit‐data in a given formation. 
	 * @param Unit – the interface ptr you’re looking for 
	 * @param FormationData – the *live* formation (by reference) 
	 * @param OutFormationUnit – will be set to point *inside* FormationData.FormationUnits 
	 * @return true if found, false (and reports an error) otherwise 
	 */
	bool GetUnitInFormation(
		const TWeakInterfacePtr<ICommands>& Unit,
		FFormationData* FormationData,
		FFormationUnitData*& OutFormationUnit) const;


	void OnCompleteFormationReached(
		FFormationData* Formation);

	void OnFormationReachedFinalDestination(FFormationData* Formation);
	void RegisterValidFormationUnitsAsIdle(const FFormationData& Formation);

	/** 
     * Populate FormationUnits[] with each unit’s offset vector 
     * based on their radius, max row width, and waypoint-forward = +X, right = +Y. 
     */
	void InitFormationOffsets(
		FFormationData& OutFormationData,
		const TMap<TWeakInterfacePtr<ICommands>, float>& RadiusMap,
		int32 MaxFormationWidth, const float FormationOffSetMlt) const;

	/** Kick off movement on row 0 toward the first waypoint. */
	void StartFormationMovement(FFormationData& Formation);

	/** 
     * Debug‐draw the current waypoint, each unit’s offset location, 
     * and its navmesh‐projected point, plus the unit’s name above it. 
     */
	void DebugDrawFormation(const FFormationData& Formation) const;

	bool GetIsFormationUnitIdle(const FFormationUnitData& Unit) const;

	void OnFormationUnitIdleReorderMove(
		FFormationUnitData& FormationUnit,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection,
		const int32 FormationID);

	void TeleportFormationUnitInWayPointDirection(
		const FFormationUnitData& FormationUnit,
		const FVector& WaypointLocation,
		const FRotator& WaypointDirection) const;

	void CleanupInvalidFormations();
	void OnFormationUnitInvalidAddBackSupply(const int32 AmountFormationUnitsInvalid);

	// On destroy delegate we use from actors that reached only accepts UFunctions.
	UFUNCTION()
	void OnFormationUnitDiedPostReachFinal(AActor* DestroyedActor);

	void RefundUnitWaveSupply(const int32 AmountToRefund);

	// ------------------------------------------------------------------
	// --------------Begin Formation Grid Helpers. --------------------
	// ------------------------------------------------------------------

	// Gather all units in insertion order from the radius map.
	TArray<TWeakInterfacePtr<ICommands>> GatherFormationUnits(
		const TMap<TWeakInterfacePtr<ICommands>, float>& RadiusMap) const;

	// From Units[startIndex .. startIndex+unitsInRow), collect each one's radius.
	TArray<float> GatherRowRadii(
		const TArray<TWeakInterfacePtr<ICommands>>& Units,
		int32 StartIndex,
		int32 UnitsInRow,
		const TMap<TWeakInterfacePtr<ICommands>, float>& RadiusMap) const;

	// Return the maximum value in RowRadii (or zero if empty).
	float ComputeMaxRadiusInRow(const TArray<float>& RowRadii) const;

	// Given how far back the row sits, the column index, and that row's radii, compute the FVector offset.
	FVector ComputeOffsetForUnit(
		float RowBackOffset,
		int32 ColumnIndex,
		const TArray<float>& RowRadii, const float FormationOffsetMlt) const;

	bool TeleportActorWithCheck(AActor* ValidUnit,
		const FVector& TeleportLocation,
		const FRotator& TeleportRotation) const;


	// ------------------------------------------------------------------
	// --------------Begin Formation Grid Helpers. --------------------
	// ------------------------------------------------------------------

	static void Debug(const FString& Message);

	void DebugFormationReached(FFormationData* ReachedFormation) const;

	void DebugStringAtLocation(const FString& Message, const FVector& Location, const FColor& Color = FColor::Red,
	                           float Duration = 5.0f) const;

	void DebugTeleportAttempt(const FColor& TpColor, const FVector& Location) const;

	void AttemptUnstuckWithTeleport(
	FFormationUnitData& FormationUnit,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection,
	UNavigationSystemV1* NavSys);

	/**
	 * @brief Counts units as arrived that stay right at their spot while their move never ends. Without this the rest
	 * of the group waited there for good.
	 * @param Formation An attack-move formation on its way to a waypoint.
	 */
	void AcceptUnitsShufflingAtTheirSpot(FFormationData& Formation) const;

	/**
	 * @brief The short nudge fails on a river bed or in a crater. This lifts a vehicle out, or past what blocks it.
	 * @param FormationUnit The stuck unit; anything but a vehicle is left alone.
	 * @param WaypointLocation Centre of the formation's next waypoint.
	 * @param WaypointDirection Direction of the formation there.
	 * @return Whether the vehicle has a way on and may be ordered again.
	 */
	bool TryRescueStuckVehicle(FFormationUnitData& FormationUnit, const FVector& WaypointLocation,
	                           const FRotator& WaypointDirection) const;

	void AttemptUnStuckSquad(
		const FFormationUnitData& FormationUnit) const;
};
