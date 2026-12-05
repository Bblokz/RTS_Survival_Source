// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Navigation/RTSNavAI/IRTSNavAI.h"
#include "VehicleAI/VehicleAIController.h"
#include "AITankMaster.generated.h"

class UTrackPathFollowingComponent;
struct FAIRequestID;
struct FNavLocation;
struct FPathFollowingResult;
// Forward Declaration
class RTS_SURVIVAL_API ATankMaster;
/**
 * 
 */

USTRUCT()
struct FTankSteering
{
	GENERATED_BODY()
	float LeftTrack;
	float RightTrack;
};

enum class EQueuedTankMovementRequestState : uint8
{
	None,
	Issuing,
	Active
};

enum class ETankMovementRequestOwner : uint8
{
	None,
	QueuedCommand,
	TurretRange
};

/** Couples one physical path request to the subsystem that is allowed to consume its result. */
struct FQueuedTankMovementRequest
{
	EQueuedTankMovementRequestState State = EQueuedTankMovementRequestState::None;
	ETankMovementRequestOwner Owner = ETankMovementRequestOwner::None;
	FAIRequestID RequestID;
	EAbilityID CompletionAbility = EAbilityID::IdNoAbility;
	uint64 CommandExecutionSerial = 0;
	uint64 TurretRangePursuitSerial = 0;
	// Kept so a repath of this request ends as far from the goal as the original request.
	float GoalAcceptanceRadiusOverride = -1.f;
};


/**
 * @brief AI controller for tank masters that centralises tank-only navigation handling and diagnostics.
 */
UCLASS()
class RTS_SURVIVAL_API AAITankMaster : public AVehicleAIController, public IRTSNavAIInterface
{
	GENERATED_BODY()
	
public:
	AAITankMaster(const FObjectInitializer& ObjectInitializer);
	
	UFUNCTION(BlueprintPure)
	inline ATankMaster* GetControlledTank() const { return ControlledTank; };

	// Stops all AI brain logic.
	void StopBehaviourTreeAI();

	// overwritten in chaos tank AI to directly set movement controls. Stops movement using BP instance
	// for derived Tankmasters.
	virtual void StopMovement() override;
	
	// /**
	//  * @brief Calculates the path towards locationMoveTo, stores all points in TLocationsToDestination
	//  * resets the CurrentLocationIndex
	//  * @param locationMoveTo: The location to which the path of points is calculated.
	//  * @param bFoundPath: Whether a valid path was found.
	//  * @post CurrentLocationIndex = -1.
	//  */ 
	// UFUNCTION(BlueprintCallable, Category = "AI pathfinding")
	// TArray<FVector> SearchPathToLocation(
	// 	const FVector& locationMoveTo,
	// 	bool& bFoundPath);

	inline void SetMoveToLocation(const FVector& Location) {m_MoveToLocation = Location;};

	/**
	 * @brief Keeps movement issuing in C++ so tracked tanks can bypass BT handoff gaps that cause COL stutter.
	 * @param Location Destination used for the active move request.
	 * @note Direct controller move requests need explicit queue-completion wiring in OnMoveCompleted.
	 */
	bool MoveToLocationWithGoalAcceptance(const FVector Location, const float GoalAcceptanceRadiusOverride = -1.f);

	/**
	 * @brief Issues a move whose terminal result may resolve only the command execution that created it.
	 * @param Location Destination used by pathfinding.
	 * @param CompletionAbility Queue ability that owns this movement phase.
	 * @param CommandExecutionSerial Token captured when the owning command execution started.
	 * @param GoalAcceptanceRadiusOverride Optional acceptance radius used instead of the vehicle default.
	 * @return True when movement started or the already-at-goal result was accepted for deferred resolution.
	 */
	bool IssueQueuedMovementRequest(
		const FVector& Location,
		EAbilityID CompletionAbility,
		uint64 CommandExecutionSerial,
		float GoalAcceptanceRadiusOverride = -1.f);

	/**
	 * @brief Issues auxiliary range-closing movement without granting it authority over the command queue.
	 * @param Location Latest target location reported by the turret.
	 * @param TurretRangePursuitSerial Token owned by the tank's current turret pursuit.
	 * @return True when movement started or an immediate result was accepted for deferred resolution.
	 */
	bool IssueTurretRangeMovementRequest(
		const FVector& Location,
		uint64 TurretRangePursuitSerial);

	/**
	 * @brief Plans the move that is under way again, for a vehicle held up by vehicles that parked on its path.
	 * The command that owns the move keeps owning it; nothing changes when no path at least as good is found.
	 * @param GoalLocation Where the move that is under way goes.
	 * @param bAcceptFartherPathEnd Take the new path even when it ends farther from the goal: a building that deployed
	 * on the goal makes every path partial, and the old one would drive into it.
	 * @return True when the vehicle now follows a new path.
	 */
	bool TryRepathActiveMovementRequest(const FVector& GoalLocation, bool bAcceptFartherPathEnd = false);

	/** Clears all completion ownership without aborting the physical path, allowing seamless request replacement. */
	void ClearMovementRequestOwnership();

	/** Clears only the matching turret pursuit, preventing an old cleanup from discarding a newer owner. */
	void ClearTurretRangeMovementRequestOwnership(uint64 TurretRangePursuitSerial);

	/** @return True while the supplied command execution is issuing or owns an active request. */
	bool GetHasQueuedMovementRequestOwnership(uint64 CommandExecutionSerial) const;

	/** @return True while the supplied turret pursuit is issuing or owns an active request. */
	bool GetHasTurretRangeMovementRequestOwnership(uint64 TurretRangePursuitSerial) const;

	// Ensures harvesters keep UE blocked-move detection disabled throughout harvesting.
	void SetHarvesterMoveBlockDetectionSuppressed(const bool bShouldSuppress);

	virtual void SetDefaultQueryFilter(const TSubclassOf<UNavigationQueryFilter> NewDefaultFilter) override final;

	virtual void OnQueuedMovementRequestFailed(
		EAbilityID FailedMovementAbility,
		uint64 CommandExecutionSerial);
protected:

	virtual void OnPossess(APawn* InPawn) override;

	virtual void BeginPlay() override;

	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	virtual void OnQueuedMovementCompleted(
		EAbilityID CompletedMovementAbility,
		uint64 CommandExecutionSerial);
	virtual void OnQueuedMovementFailed(
		EAbilityID FailedMovementAbility,
		uint64 CommandExecutionSerial,
		EPathFollowingResult::Type FailedMovementResultCode);

	
	TArray<FVector> TLocationsToDestination;

	// Used in BT to obtain the location to move to.
	UFUNCTION(BlueprintCallable)
	inline FVector GetMoveToLocation() const {return m_MoveToLocation;}; 
	
	/** @brief specifies the navigation filter used for tanks */
    UPROPERTY(BlueprintReadWrite)
    TSubclassOf<UNavigationQueryFilter> NavFilterTank;

	virtual void FindPathForMoveRequest(const FAIMoveRequest& MoveRequest, FPathFindingQuery& Query, FNavPathSharedPtr& OutPath) const override final;

	/** @brief: the tank controlled by this AI */
	UPROPERTY(BlueprintReadOnly)
	ATankMaster* ControlledTank;

private:

	// Set by controlled unit, used for movement behaviour trees.
	FVector m_MoveToLocation;

	bool GetIsValidControlledTank() const;
	bool GetIsValidVehiclePathComp() const;

	void OnPossess_SetupNavAgent(APawn* InPawn) const;
	void OnPosses_ConfigureBlockingDectionDistanceWithRTSRadius(ATankMaster* MyControlledTank);

	void OnFindPath_ClearOverlapsForNewMovement() const;

	/**
	 * @brief Ensures physics drift cannot leave a tank without a filter-valid pathfinding start.
	 * @param Location The desired world-space destination for this command.
	 * @param GoalAcceptanceRadius The acceptance radius used for this move request.
	 * @return Unreal request result containing both start status and the allocated request id.
	 */
	FPathFollowingRequestResult TryMoveToLocationWithOffNavRecovery(
		const FVector& Location,
		float GoalAcceptanceRadius);

	/**
	 * @brief Recovers an invalid start before MoveTo can emit a synchronous invalid completion.
	 * @param MoveRequest Request whose agent, nav data and filter define a valid start.
	 * @return True when the existing or recovered start can be used for pathfinding.
	 */
	bool EnsureMoveStartIsNavigable(const FAIMoveRequest& MoveRequest);

	/**
	 * @brief Mirrors the normal Recast start projection with the move request's exact filter.
	 * @param PathFindingQuery Query containing the active agent navigation context.
	 * @return True when normal pathfinding can resolve a permitted start polygon.
	 */
	bool GetIsPathFindingStartNavigable(const FPathFindingQuery& PathFindingQuery) const;

	/**
	 * @brief Moves the pawn only after a bounded, filter-valid start is proven to produce a path.
	 * @param PathFindingQuery Original move query whose start could not be resolved normally.
	 * @return True when the pawn was safely repositioned for the original move request.
	 */
	bool TryRecoverMoveStartToFilterValidLocation(const FPathFindingQuery& PathFindingQuery);

	/**
	 * @brief Keeps the recovery from putting the tank inside another hull, now that hulls are solid.
	 * @param PathFindingQuery Query containing the original nav-agent start and exact navigation context.
	 * @param InOutRecoveryNavigationLocation Nearest filter-valid location; replaced by one free of vehicles when found.
	 * @return False when every valid spot within reach is taken by another hull; the tank is then not moved.
	 */
	bool PreferRecoveryLocationClearOfVehicles(
		const FPathFindingQuery& PathFindingQuery,
		FNavLocation& InOutRecoveryNavigationLocation) const;

	/**
	 * @brief Finds the nearest polygon permitted by the exact tank filter within the unit-sized recovery area.
	 * @param PathFindingQuery Query supplying the start, nav data and filter.
	 * @param OutRecoveryNavigationLocation Receives the permitted recovery polygon and location.
	 * @return True when the active filter accepts the projected polygon.
	 */
	bool TryProjectFilterValidRecoveryLocation(
		const FPathFindingQuery& PathFindingQuery,
		FNavLocation& OutRecoveryNavigationLocation) const;

	/**
	 * @brief Prevents recovery from moving a tank across an excluded region wider than the unit itself.
	 * @param PathFindingStartLocation Original nav-agent start location.
	 * @param RecoveryNavigationLocation Filter-valid projected location.
	 * @return True when the projection displacement is nonzero and within the cached formation radius.
	 */
	bool GetIsRecoveryProjectionWithinBounds(
		const FVector& PathFindingStartLocation,
		const FVector& RecoveryNavigationLocation) const;

	/**
	 * @brief Avoids mutating physics unless the projected start can serve the original request.
	 * @param PathFindingQuery Original move query to validate from the recovery point.
	 * @param RecoveryNavigationLocation Filter-valid location used as the validation start.
	 * @return True when regular or partial pathfinding succeeds from the recovery point.
	 */
	bool GetDoesRecoveryPointProducePath(
		const FPathFindingQuery& PathFindingQuery,
		const FNavLocation& RecoveryNavigationLocation) const;

	/**
	 * @brief Preserves the actor/nav-agent offset while resetting inertia that caused the invalid start.
	 * @param PathFindingQuery Query containing the original nav-agent start and exact navigation context.
	 * @param RecoveryNavigationLocation Filter-valid nav-agent destination.
	 * @return True when the corrected transform remains valid for the active filter.
	 */
	bool TryTeleportPawnToRecoveryLocation(
		const FPathFindingQuery& PathFindingQuery,
		const FVector& RecoveryNavigationLocation);
	
	UPROPERTY()
	TObjectPtr<UTrackPathFollowingComponent> m_VehiclePathComp;

	// Request identity and command token must remain coupled until one matching terminal callback consumes both.
	FQueuedTankMovementRequest M_QueuedMovementRequest;

	void ResetQueuedMovementRequestOwnership();
	bool GetDoesCommandExecutionStillOwnRequest(
		EAbilityID ExpectedAbility,
		uint64 CommandExecutionSerial) const;
	void DeferQueuedMovementCompletion(EAbilityID CompletionAbility, uint64 CommandExecutionSerial);
	void DeferQueuedMovementRequestFailure(EAbilityID FailedAbility, uint64 CommandExecutionSerial);
	void DeferTurretRangeMovementResult(
		uint64 TurretRangePursuitSerial,
		EPathFollowingResult::Type MovementResultCode);
	void DispatchTurretRangeMovementResult(
		uint64 TurretRangePursuitSerial,
		EPathFollowingResult::Type MovementResultCode) const;

	// Bounds recovery to the unit's stable formation footprint so barriers cannot be crossed by correction.
	float M_FormationUnitInnerRadius = 0.0f;

	void DebugFoundPathCost(const FNavPathSharedPtr& OutPath) const;
	void DebugPathPointsAndFilter(const FNavPathSharedPtr& OutPath, const FAIMoveRequest& MoveRequest) const;
	void DebugPathFollowingResult(const FPathFollowingResult& Result) const;
	void DebugPathFollowingResult_Draw(const FString& DebugText, const FColor& DebugColor, const ATankMaster* ValidTankMaster) const;

};
