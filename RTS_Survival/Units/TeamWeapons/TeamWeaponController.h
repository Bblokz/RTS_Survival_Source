// Copyright (C) 2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInUnit/DigInUnit.h"
#include "RTS_Survival/Weapons/Turret/TurretOwner/TurretOwner.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponMover.h"
#include "RTS_Survival/Units/TeamWeapons/CrewFormation/TeamWeaponCrewFormation.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponState/TeamWeaponState.h"
#include "RTS_Survival/Units/TeamWeapons/CrewPositions/CrewPositionType.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/TeamWeaponCrewMontages/TeamWeaponCrewMontages.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "TeamWeaponController.generated.h"

class ATeamWeapon;
class ATeamWeaponController;
class UAnimatedTextWidgetPoolManager;
class AActor;
class UCrewPosition;
class UTeamWeaponDigInComponent;
class UTowedActorComponent;
class UVehicleTowComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(
	FOnTeamWeaponAbandonedForInsufficientCrew,
	ATeamWeaponController*);
DECLARE_MULTICAST_DELEGATE_OneParam(
	FOnControlledTeamWeaponLost,
	ATeamWeaponController*);

USTRUCT()
struct FTeamWeaponCrewAssignment
{
	GENERATED_BODY()

	void Reset()
	{
		M_Operators.Reset();
		M_Guards.Reset();
		M_RequiredOperators = 0;
	}

	bool GetHasEnoughOperators() const
	{
		return M_RequiredOperators > 0 && M_Operators.Num() >= M_RequiredOperators;
	}

	int32 M_RequiredOperators = 0;

	UPROPERTY()
	TArray<TWeakObjectPtr<ASquadUnit>> M_Operators;

	UPROPERTY()
	TArray<TWeakObjectPtr<ASquadUnit>> M_Guards;
};

USTRUCT()
struct FTeamWeaponDeferredAction
{
	GENERATED_BODY()

	void Reset()
	{
		M_AbilityId = EAbilityID::IdNoAbility;
		M_TargetLocation = FVector::ZeroVector;
		M_TargetRotation = FRotator::ZeroRotator;
		M_TargetActor = nullptr;
		bM_HasLocation = false;
		bM_HasRotation = false;
		bM_HasTargetActor = false;
		bM_ShouldTriggerDoneExecuting = true;
		bM_IsInternalTurretRotation = false;
	}

	/**
	 * @brief Initializes the action payload so deferred execution can be deterministic.
	 * Captures only the data needed for the intended command and clears unused fields.
	 *
	 * @param AbilityId Command to execute after packing or deploying completes.
	 * @param bInHasLocation True when the command requires a location.
	 * @param InTargetLocation Target location for movement-like commands.
	 * @param bInHasRotation True when the command requires a rotation.
	 * @param InTargetRotation Desired facing for rotation-like commands.
	 * @param InTargetActor Optional actor target for actor-based commands.
	 */
	void InitForCommand(const EAbilityID AbilityId, const bool bInHasLocation, const FVector& InTargetLocation,
	                    const bool bInHasRotation, const FRotator& InTargetRotation, AActor* InTargetActor,
	                    const bool bInShouldTriggerDoneExecuting = true,
	                    const bool bInIsInternalTurretRotation = false)
	{
		Reset();
		M_AbilityId = AbilityId;
		bM_HasLocation = bInHasLocation;
		bM_HasRotation = bInHasRotation;
		bM_HasTargetActor = InTargetActor != nullptr;
		M_TargetLocation = InTargetLocation;
		M_TargetRotation = InTargetRotation;
		M_TargetActor = InTargetActor;
		bM_ShouldTriggerDoneExecuting = bInShouldTriggerDoneExecuting;
		bM_IsInternalTurretRotation = bInIsInternalTurretRotation;
	}

	EAbilityID GetAbilityId() const { return M_AbilityId; }
	bool GetHasAction() const { return M_AbilityId != EAbilityID::IdNoAbility; }
	bool GetHasLocation() const { return bM_HasLocation; }
	bool GetHasRotation() const { return bM_HasRotation; }
	bool GetHasTargetActor() const { return bM_HasTargetActor; }
	bool GetShouldTriggerDoneExecuting() const { return bM_ShouldTriggerDoneExecuting; }
	bool GetIsInternalTurretRotation() const { return bM_IsInternalTurretRotation; }
	const FVector& GetTargetLocation() const { return M_TargetLocation; }
	const FRotator& GetTargetRotation() const { return M_TargetRotation; }
	TWeakObjectPtr<AActor> GetTargetActor() const { return M_TargetActor; }

private:
	EAbilityID M_AbilityId = EAbilityID::IdNoAbility;
	FVector M_TargetLocation = FVector::ZeroVector;
	FRotator M_TargetRotation = FRotator::ZeroRotator;
	TWeakObjectPtr<AActor> M_TargetActor;
	bool bM_HasLocation = false;
	bool bM_HasRotation = false;
	bool bM_HasTargetActor = false;
	bool bM_ShouldTriggerDoneExecuting = true;
	bool bM_IsInternalTurretRotation = false;
};


USTRUCT()
struct FTeamWeaponRotationRequest
{
	GENERATED_BODY()

	void Reset()
	{
		M_TargetRotation = FRotator::ZeroRotator;
		bM_IsActive = false;
		bM_ShouldTriggerDoneExecuting = false;
		bM_IsInternalTurretRotation = false;
		M_CompletionAbilityId = EAbilityID::IdNoAbility;
	}

	FRotator M_TargetRotation = FRotator::ZeroRotator;
	bool bM_IsActive = false;
	bool bM_ShouldTriggerDoneExecuting = false;
	bool bM_IsInternalTurretRotation = false;
	EAbilityID M_CompletionAbilityId = EAbilityID::IdNoAbility;
};

/**
 * @brief One operator of the team weapon paired with the crew position (and role) it was assigned to.
 * Armed means the operator was settled on its crew position while deployed and its anim instance plays the role.
 */
USTRUCT()
struct FTeamWeaponCrewAnimationSlot
{
	GENERATED_BODY()

	bool GetHasRole() const { return M_CrewRole != ECrewPositionType::None; }

	UPROPERTY()
	TWeakObjectPtr<ASquadUnit> M_Operator;

	UPROPERTY()
	TWeakObjectPtr<UCrewPosition> M_CrewPosition;

	ECrewPositionType M_CrewRole = ECrewPositionType::None;

	// Set once the operator was settled on its crew position while Ready_Deployed and the anim instance was armed.
	bool bM_IsArmed = false;
};

/**
 * @brief Tracks which operator animates which crew role so arming and disarming stay deterministic.
 * Rebuilt whenever the crew assignment changes; slots follow the sorted crew position order.
 */
USTRUCT()
struct FTeamWeaponCrewAnimationState
{
	GENERATED_BODY()

	void Reset()
	{
		M_Slots.Reset();
		M_TeamWeaponSquadSubtype = ESquadSubtype::Squad_None;
	}

	bool GetHasSlotsToArm() const
	{
		for (const FTeamWeaponCrewAnimationSlot& Slot : M_Slots)
		{
			if (not Slot.bM_IsArmed && Slot.GetHasRole() && Slot.M_Operator.IsValid())
			{
				return true;
			}
		}
		return false;
	}

	bool GetHasArmedSlots() const
	{
		for (const FTeamWeaponCrewAnimationSlot& Slot : M_Slots)
		{
			if (Slot.bM_IsArmed)
			{
				return true;
			}
		}
		return false;
	}

	UPROPERTY()
	TArray<FTeamWeaponCrewAnimationSlot> M_Slots;

	ESquadSubtype M_TeamWeaponSquadSubtype = ESquadSubtype::Squad_None;
};

/**
 * @brief The deploy or pack the operators play their one-shot crew montage for.
 * Operators still walking to their crew position when it starts get the montage late, over the time that is left.
 */
USTRUCT()
struct FTeamWeaponCrewTransitionState
{
	GENERATED_BODY()

	void Reset()
	{
		bM_IsActive = false;
		M_HandledOperators.Reset();
	}

	ETeamWeaponCrewTransition M_Transition = ETeamWeaponCrewTransition::Deploy;

	bool bM_IsActive = false;

	// Operators that started their montage (or were skipped) for this transition; each plays it at most once.
	UPROPERTY()
	TArray<TWeakObjectPtr<ASquadUnit>> M_HandledOperators;
};

/** An ability taken off the command card while the gun is dug in, and the card slot it goes back to. */
USTRUCT()
struct FTeamWeaponDigInRemovedAbility
{
	GENERATED_BODY()

	UPROPERTY()
	FUnitAbilityEntry Entry;

	int32 SlotIndex = INDEX_NONE;
};

/** Command card while dug in: Break Cover instead of Dig In, and no moving, turning or towing out of the pit. */
USTRUCT()
struct FTeamWeaponDigInCardState
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTeamWeaponDigInRemovedAbility> RemovedAbilities;

	bool bIsApplied = false;
};

/**
 * @brief Squad controller that coordinates team weapon crews and keeps their weapon synchronized during moves.
 * Ensures the weapon follows the crew spacing so the emplacement stays aligned with its operators.
 */
UCLASS()
class ATeamWeaponController : public ASquadController, public ITurretOwner, public IDigInUnit
{
	GENERATED_BODY()

public:
	ATeamWeaponController();
	FOnTeamWeaponAbandonedForInsufficientCrew OnTeamWeaponAbandonedForInsufficientCrew;
	FOnControlledTeamWeaponLost OnControlledTeamWeaponLost;
	bool RequestInternalRotateTowards(const FRotator& DesiredRotation);
	bool GetIsReadyDeployed() const;
	void OnControlledTeamWeaponDied();
	float GetTeamWeaponArc() const;
	float GetTeamWeaponRange()const;
	virtual float GetSquadRange() override;
	bool PrepareToAdoptAbandonedTeamWeapon(ATeamWeapon* AbandonedTeamWeapon);
	bool GetHasControlledTeamWeapon() const;
	ETeamWeaponState GetTeamWeaponState() const { return M_TeamWeaponState; }
	/** @return Whether this crewman is so near that only the gun decides where he stands. True without a gun. */
	bool GetIsAtGun(const ASquadUnit& Crewman) const;
	void NetCopy_SetTeamState(ETeamWeaponState State);
	ESquadSubtype NetCopy_CrewSubtype() const { return GetTeamWeaponSquadSubtypeForCrewAnimations(); }
	bool GetIsRotationRequestActive() const { return M_RotationRequest.bM_IsActive; }
	// Pending actions, crew counts and flags; used by the team weapon map test to explain a gun that ignores an order.
	FString GetOrderDebugDescription() const;
	// Silent: null while abandoned or before the weapon spawned.
	ATeamWeapon* GetControlledTeamWeaponNoReport() const;
	void GetCrewOperators(TArray<ASquadUnit*>& OutOperators) const;
	void GetCrewGuards(TArray<ASquadUnit*>& OutGuards) const;
	// World location of the crew position the operator at this index belongs to; false when it has none.
	bool TryGetOperatorCrewPositionLocation(const int32 OperatorIndex, FVector& OutLocation) const;
	void SetTargetPreference(const ETargetPreference TargetPreference) override;
	UTowedActorComponent* GetControlledTeamWeaponTowedActorComponentNoReport();
	const UTowedActorComponent* GetControlledTeamWeaponTowedActorComponentNoReport() const;
	virtual bool GetSquadAlreadyHasTeamWeapon() const override;
	/**
	 * @brief Captures operator-specific death context before the dying unit is removed from the crew assignment.
	 * @param SquadUnit Unit whose current operator assignment should be checked.
	 * @param OutTeamWeaponSquadSubtype Team-weapon subtype used to resolve the death montage stance override.
	 * @return True when the unit is currently assigned as a team-weapon operator.
	 */
	bool TryGetOperatorDeathMontageSubtype(
		const ASquadUnit* SquadUnit,
		ESquadSubtype& OutTeamWeaponSquadSubtype) const;
	virtual TArray<UWeaponState*> GetWeaponsOfSquad() override;
	virtual void ExecuteDetachTowCommand() override;

	virtual void OnActorBeingTowed(AActor* TowingVehicle, UVehicleTowComponent* TowComp) override;
	

protected:
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool TryLoadSquadUnitsFromMapSetup() override;
	virtual void OnAllSquadUnitsLoaded() override;
	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override;
	virtual void TerminateMoveCommand() override;
	virtual void ExecutePatrolCommand(const FVector PatrolToLocation) override;
	virtual void ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand) override;
	virtual void TerminateRotateTowardsCommand() override;
	virtual void ExecuteAttackCommand(AActor* TargetActor) override;
	virtual ECommandQueueError AttackActorBeforeActiveCommand(AActor* Target) override;
	/** @return False while packing or deploying: those timers end in the deferred action of the running command. */
	virtual bool GetCanStartAttackMoveEngagement() const override;
	virtual void TerminateAttackCommand() override;
	virtual void ExecuteAttackGroundCommand(const FVector GroundLocation) override;
	virtual void TerminateAttackGroundCommand() override;
	virtual void ExecuteAimAbilityCommand(FVector TargetLocation, EAimAbilityType AimAbilityType) override;
	virtual void TerminateAimAbilityCommand(EAimAbilityType AimAbilityType) override;
	virtual void ExecuteDigIn() override;
	virtual void TerminateDigIn() override;
	virtual void ExecuteBreakCover() override;
	virtual void TerminateBreakCover() override;
	virtual void OnUnitIdleAndNoNewCommands() override;
	virtual void OnSquadUnitOutOfRange(
		const FVector& TargetLocation,
		EAbilityID CombatAbility) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void UpdateControllerPositionToAverage() override;
	virtual bool NetCopy_TryGetLocation(FVector& OutLocation) const override;
	// The controller stands on the gun while crewed, so the bar stays there; an abandoned gun's crew is a plain squad.
	virtual bool GetShouldAnchorHealthBarToSoldier() const override;
	virtual void UnitInSquadDied(ASquadUnit* UnitDied, bool bUnitSelected, ERTSDeathType DeathType) override;
	virtual void OnSquadUnitCommandComplete(EAbilityID CompletedAbilityID) override;

	virtual void TerminateDetachTowCommand() override;

	/**
	 * @brief Assigns paths while preserving operator spacing so the weapon shadow stays stable.
	 * Avoids random offsets for crew so the weapon remains centered on their formation.
	 *
	 * @details Operators receive a path offset based on their starting spacing, keeping their
	 *          relative distances intact while the rest of the squad uses standard spread offsets.
	 *
	 * @param MoveToLocation Destination used for path creation.
	 * @param SquadPath Shared base path to clone and offset per unit.
	 * @return Pathfinding error result for the assignment step.
	 */
	virtual ESquadPathFindingError GeneratePaths_Assign(const FVector& MoveToLocation,
	                                                    const FNavPathSharedPtr& SquadPath) override;

	/** @brief Begins packing so the controller can issue a post-pack action once ready. */
	virtual void StartPacking();

	/** @brief Begins deploying so the weapon can return to a firing-ready state. */
	virtual void StartDeploying();

private:
	void SpawnTeamWeapon();
	void StopOperatorWalksAfterSpawnSnap();

	bool TrySetupSquadUnitsAndTeamWeaponFromMapSetup();
	bool TrySetupSquadUnitsFromMapSetup();
	bool TrySetupTeamWeaponFromMapSetup();
	bool AdoptAbandonedTeamWeapon(ATeamWeapon* AbandonedTeamWeapon);
	bool GetIsValidMapSetupTeamWeapon() const;
	void AssignCrewToTeamWeapon();
	void HandlePushedMoverArrived();
	void HandlePushedMoverFailed(const FString& FailureReason);

	// Only true inside AttackActorBeforeActiveCommand: the move stops for a fight, it did not fail, and the gun that
	// stopped halfway has to deploy where it stands.
	bool bM_IsStoppingMoveForAttackMoveEngagement = false;
	void SetTeamWeaponState(const ETeamWeaponState NewState);
	void TryAbandonTeamWeaponForInsufficientCrew();
	void AbandonTeamWeapon();
	void RegisterControlledTeamWeaponDestroyedCallback();
	void SetupBarrage();
	void IssuePostDeployBarrage();
	void FinishBarrageMove(bool bSucceeded);
	void InterruptBarrage();
	void RemoveControlledTeamWeaponDestroyedCallback();
	UFUNCTION()
	void HandleControlledTeamWeaponDestroyed(AActor* DestroyedActor);
	bool GetIsGameShuttingDown() const;
	bool GetIsValidTeamWeapon() const;
	// Silent: abandoning or losing the weapon is a normal state for these callers.
	bool GetIsValidTeamWeaponNoReport() const;
	bool GetIsPushedWeaponLeadsMovementType() const;
	bool GetIsValidTeamWeaponMover() const;
	bool GetIsValidAnimatedTextWidgetPoolManager() const;
	// ---- Dig-in (sandbag pit on the gun's UTeamWeaponDigInComponent) ----
	bool GetIsValidTeamWeaponDigIn() const;
	bool GetIsTeamWeaponDigInActive() const;
	void StartTeamWeaponDigIn();
	// Removes the pit and its protection and gives back the command card and the hull; completes no command.
	void RemoveTeamWeaponDigIn();
	void ApplyDigInCommandCard();
	void RestoreCommandCardAfterDigIn();
	// A dug-in gun stays in its pit: an order on a target out of its range ends instead of moving the gun.
	void HandleTurretOutOfRangeWhileDugIn();
	bool TryGetDugInGuardPost(const int32 GuardIndex, FVector& OutLocation) const;
	// A guard left standing where a wall run went up is off the navmesh and cannot path to its post.
	void PlaceGuardOnNavMeshIfStranded(ASquadUnit& Guard) const;
	bool GetIsValidTowedActorComponent() const;
	void ResetTowRelationshipOnTeamWeaponSide(const bool bDetachTeamWeaponActor, const bool bReleaseCargoSquadUnits);
	void SetTeamWeaponAutoEngageEnabled(const bool bEnableAutoEngage) const;
	void ReleaseCargoSquadUnitsFromTow();
	void ExecuteDetachTowCommand_ResetTowedVisualState(ATeamWeapon* TeamWeaponActor) const;
	void PlaceDetachedWeaponOnNavigableGround(ATeamWeapon& TeamWeaponActor) const;
	void TickTowedWeaponAnimation(const float DeltaSeconds);
	// A deploy or pack that was under way when the truck hooked the gun must not finish on the truck.
	void CancelPendingDeployForTow();

	void BeginPlay_InitAnimatedTextWidgetPoolManager();

	/**
	 * @brief Begins the crew-led movement flow after any packing delay is resolved.
	 * Ensures the mover follows operators while the squad walks along their generated paths.
	 *
	 * @details Generates operator offsets, populates the mover crew list, issues squad movement,
	 *          and activates the mover so it can shadow the crew until arrival.
	 *
	 * @param MoveToLocation Destination for the squad and team weapon.
	 */
	void StartMoveWithCrew(const FVector MoveToLocation);
	void StartMoveWithPushedWeapon(const FVector MoveToLocation);
	// Carried guns: where carrier CarrierIndex (operators first, then guards) holds the gun, in its heading space.
	bool TryGetCarrierPost(const int32 CarrierIndex, FVector& OutLocalPost) const;
	void TickCarryLift(const float DeltaSeconds) const;

	// ---- Pushed crew formation ----
	/** Stops the crew's own walks and lets the formation keep them on their posts around the pushed gun. */
	void StartPushedCrewFormation();
	void TickPushedCrewFormation(const float DeltaSeconds);
	void BuildPushedCrewFormationMembers(TArray<FTeamWeaponFormationMember>& OutMembers) const;
	// Post of a guard walking behind the pushed gun, in the gun's heading space; spread over an arc behind it.
	FVector GetGuardTravelPostOffset(const int32 GuardIndex, const int32 GuardCount) const;
	void MoveGuardsToGuardPositionsIfMisplaced() const;
	// Guards spawn or arrive among the crew; checked now and then while deployed so they never block a post.
	void TickGuardPlacement(const float DeltaSeconds);
	// An in-place turn still running when a push starts would turn the gun against the mover.
	void CancelRotationRequestForMove();
	// A guard on or next to a crew position shoves the operator off his post.
	bool GetIsGuardMisplaced(const ASquadUnit& Guard) const;
	void IssueGuardEngageFlowMoves() const;
	// ---- End pushed crew formation ----

	void ExecuteSquadMoveAlongAssignedPaths(const EAbilityID AbilityId) const;
	void ApplyPushedMoveSpeedOverrideToSquad();
	void RestorePushedMoveSpeedOverride();

	/**
	 * @brief Starts the deployment timer so the weapon returns to a firing-ready state.
	 * Provides player feedback during the wait using animated text.
	 *
	 * @details Uses the configured deployment time to transition from packed to deployed,
	 *          updating the team weapon state only when the timer completes.
	 */
	void StartDeployingTeamWeapon();

	/** @brief Cached timer callback that finalizes the packing sequence. */
	void HandlePackingTimerFinished();

	/** @brief Cached timer callback that finalizes the deployment sequence. */
	void HandleDeployingTimerFinished();

	void SetPostPackActionForMove(const FVector MoveToLocation);
	void StartInternalOutOfRangeReposition(const FVector MoveToLocation, AActor* TargetActor);
	void HandleInternalOutOfRangeMoveCompleted(const bool bMoveSucceeded);
	void CancelInternalOutOfRangeMove();
	bool GetHasPendingMovePostPackAction() const;

	void SetPostPackActionForRotate(const FRotator& DesiredRotation, const EAbilityID AbilityId,
	                                 const bool bShouldTriggerDoneExecuting,
	                                 const bool bIsInternalTurretRotation);
	void SetPostDeployActionForAttack(AActor* TargetActor);
	void SetPostDeployActionForAttackGround(const FVector& GroundLocation);
	// Packs first when deployed; the queued post-pack rotation and post-deploy action finish the turn.
	bool StartInternalRotateFromCurrentState(const FRotator& DesiredRotation);
	bool GetShouldIgnoreAttackExecuteBecauseAttackAlreadyActive(AActor* NewTargetActor);
	void ApplyCrewRoleWeaponRestrictions() const;
	void IssueSpecificEngageForGuards(AActor* TargetActor) const;
	void IssueAttackGroundForGuards(const FVector& GroundLocation) const;
	void TerminateSpecificEngageForGuards() const;
	void TerminateAttackGroundForGuards() const;
	void HandleMainAttackTargetBecameInvalid(const FString& Reason);
	void StartRotationRequest(const FRotator& DesiredRotation, const bool bShouldTriggerDoneExecuting,
	                         const EAbilityID CompletionAbilityId, const bool bIsInternalTurretRotation);
	void TickRotationRequest(const float DeltaSeconds);
	void RotateControllerAndTeamWeapon(const float StepYaw);
	void FinishRotationRequest();
	void AttachCrewForRotation();
	void DetachCrewAfterRotation();
	void SnapOperatorsToCrewPositions();
	void SnapOperatorsToCrewPositionsDuringRotation();
	/** Teleports one operator onto its crew position via the landscape trace; false when no landscape was hit. */
	bool SnapOperatorToCrewPosition(ASquadUnit* SquadUnit, const UCrewPosition* CrewPosition) const;
	bool TryGetLandscapeTeleportLocationForCrewPosition(const ASquadUnit* SquadUnit,
	                                                    const FVector& CrewPositionLocation,
	                                                    FVector& OutTeleportLocation) const;
	void MoveGuardsToRandomGuardPositions() const;
	bool TryGetRandomGuardLocation(FVector& OutGuardLocation) const;
	FVector GetMoveLocationWithinTurretRange(const FVector& TargetLocation, const ACPPTurretsMaster* CallingTurret) const;
	void TryIssuePostPackAction();
	void IssuePostPackAction();
	void IssuePostPackAction_Move();
	void IssuePostPackAction_Rotate();
	void TryIssuePostDeployAction();
	void IssuePostDeployAction();
	void IssuePostDeployAction_Attack();
	void IssuePostDeployAction_AttackGround();
	void UpdateCrewMoveOffsets();
	bool TryGetCrewMemberOffset(const ASquadUnit* SquadUnit, FVector& OutOffset) const;
	bool GetIsCrewOperator(const ASquadUnit* SquadUnit) const;
	void ApplyCrewOffsetToPath(FNavPathSharedPtr& UnitPath, const FVector& CrewOffset) const;
	void ApplyNonCrewOffsetToPath(FNavPathSharedPtr& UnitPath, const FVector& UnitOffset) const;
	bool TryGetCrewPositionsSorted(TArray<UCrewPosition*>& OutCrewPositions) const;

	/**
	 * @brief Single source of truth for which crew position belongs to which operator index.
	 * Keeps crew moves, rotation snapping and crew animations from ever disagreeing.
	 * @param OperatorIndex Index into the crew assignment operator array.
	 * @param OutCrewPosition The sorted crew position matched to that operator.
	 * @return False when there is no valid crew position for the operator index.
	 */
	bool TryGetCrewPositionForOperatorIndex(const int32 OperatorIndex, UCrewPosition*& OutCrewPosition) const;
	void IssueMoveCrewToPositions();
	friend struct FTeamWeaponTextPlayer;
	void ShowDeployingAnimatedText() const;
	void ShowPackingAnimatedText() const;
	void ShowAbandoningAnimatedText() const;
	bool GetShouldAutoDeployOnIdle();

	// ---- Crew animations ----
	/** Rebuilds the role slots from the crew assignment; disarms operators that lost or changed their role. */
	void RebuildCrewAnimationSlots();
	ESquadSubtype GetTeamWeaponSquadSubtypeForCrewAnimations() const;
	/** Settled = no active path following, braking finished, and not stuck far away from the crew position. */
	bool GetIsOperatorSettledAtCrewPosition(const FTeamWeaponCrewAnimationSlot& Slot) const;
	/** Arms every un-armed role slot whose operator finished getting to its crew position; Ready_Deployed only. */
	void TryArmCrewAnimationsForSettledOperators();
	/** Snaps the operator onto its crew position and starts the role animation on its anim instance. */
	void ArmCrewAnimationSlot(FTeamWeaponCrewAnimationSlot& Slot);
	void DisarmCrewAnimationSlot(FTeamWeaponCrewAnimationSlot& Slot);
	void DisarmAllCrewAnimations();
	/** Fallback that catches operators that were already at their goal (no move completion) and external stops. */
	void TickCrewAnimationArming();
	/** Drops the arming of a slot whose anim instance lost the animation or whose operator left its position. */
	void TickArmedCrewAnimationSlot(FTeamWeaponCrewAnimationSlot& Slot);
	void ResnapArmedOperatorPushedOffPost(const FTeamWeaponCrewAnimationSlot& Slot) const;
	bool GetIsValidCrewAnimationSlotOperator(const FTeamWeaponCrewAnimationSlot& Slot) const;

	// Deploy and pack montages: one-shot, stretched over the deployment time, purely cosmetic.
	/** Call after the deploy or pack timer is set; plays the montage on every operator already on its post. */
	void StartCrewTransitionMontages(const ETeamWeaponCrewTransition Transition);
	/** Starts the montage late for operators that only now settled on their crew position. */
	void TickCrewTransitionMontages();
	void TryPlayCrewTransitionForSettledOperators();
	void PlayCrewTransitionForSlot(const FTeamWeaponCrewAnimationSlot& Slot, const float TransitionSecondsLeft);
	/** Any state but the transition's own end (Ready_Deployed / Ready_Packed) cuts the montages short. */
	void EndCrewTransitionMontages(const ETeamWeaponState NewState);
	bool GetIsCrewPositionOnWeaponRightSide(const UCrewPosition* CrewPosition) const;
	// ---- End crew animations ----

	// ---- ITurretOwner ----
	virtual int GetOwningPlayer() override;
	virtual void OnTurretOutOfRange(const FVector TargetLocation, ACPPTurretsMaster* CallingTurret) override;
	virtual void OnTurretInRange(ACPPTurretsMaster* CallingTurret) override;
	virtual void OnMountedWeaponTargetDestroyed(
		ACPPTurretsMaster* CallingTurret,
		UHullWeaponComponent* CallingHullWeapon,
		AActor* DestroyedActor,
		const bool bWasDestroyedByOwnWeapons) override;
	virtual void OnFireWeapon(ACPPTurretsMaster* CallingTurret) override;
	virtual void OnTurretWeaponReloadStart(ACPPTurretsMaster* CallingTurret, const int32 WeaponIndex,
	                                       const float ReloadTime) override;
	virtual void OnProjectileHit(const bool bBounced) override;
	virtual FRotator GetOwnerRotation() const override;
	// ---- End ITurretOwner ----

	// ---- IDigInUnit ----
	virtual void OnStartDigIn() override;
	virtual void OnDigInCompleted() override;
	virtual void OnBreakCoverCompleted() override;
	virtual void WallGotDestroyedForceBreakCover() override;
	// ---- End IDigInUnit ----

	UPROPERTY(EditDefaultsOnly, Category = "TeamWeapon")
	TSubclassOf<ATeamWeapon> TeamWeaponClass;

	UPROPERTY(EditAnywhere, Category = "MapSetupController")
	TArray<TWeakObjectPtr<ASquadUnit>> M_MapSetupSquadUnits;

	UPROPERTY(EditAnywhere, Category = "MapSetupController")
	TWeakObjectPtr<ATeamWeapon> M_MapSetupTeamWeapon;

	UPROPERTY(EditDefaultsOnly, Category = "TeamWeapon|Guard")
	float M_GuardDistance = 350.0f;

	UPROPERTY(EditDefaultsOnly, Category = "TeamWeapon|Guard")
	FVector2D M_GuardMinMaxAngle = FVector2D(-150.0f, -30.0f);

	UPROPERTY()
	TObjectPtr<ATeamWeapon> M_TeamWeapon;

	UPROPERTY()
	TWeakObjectPtr<ATeamWeapon> M_PendingAdoptedTeamWeapon;

	UPROPERTY()
	TWeakObjectPtr<UTeamWeaponMover> M_TeamWeaponMover;

	UPROPERTY()
	TMap<TObjectPtr<ASquadUnit>, float> M_PushedMoveOriginalUnitSpeeds;

	UPROPERTY()
	FTeamWeaponCrewAssignment M_CrewAssignment;

	// Keeps the crew on their posts while the gun is pushed; only active in the Moving state.
	UPROPERTY()
	FTeamWeaponPushedCrewFormation M_PushedCrewFormation;

	// Counts down to the next deployed guard placement check.
	float M_SecondsUntilGuardPlacementCheck = 0.f;

	// Per operator crew role and arming state for the full body crew montages.
	UPROPERTY()
	FTeamWeaponCrewAnimationState M_CrewAnimationState;

	// Operators playing their deploy or pack montage; only active while Deploying or Packing.
	UPROPERTY()
	FTeamWeaponCrewTransitionState M_CrewTransitionState;

	UPROPERTY()
	ETeamWeaponState M_TeamWeaponState = ETeamWeaponState::Uninitialized;

	UPROPERTY()
	TWeakObjectPtr<UAnimatedTextWidgetPoolManager> M_AnimatedTextWidgetPoolManager;

	UPROPERTY()
	TArray<FTeamWeaponCrewMemberOffset> M_CrewMoveOffsets;

	// Pending command data that should execute after packing completes.
	UPROPERTY()
	FTeamWeaponDeferredAction M_PostPackAction;

	// Pending command data that should execute after deploying completes.
	UPROPERTY()
	FTeamWeaponDeferredAction M_PostDeployAction;

	UPROPERTY()
	FTimerHandle M_DeployTimer;


	UPROPERTY()
	FTeamWeaponRotationRequest M_RotationRequest;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_SpecificEngageTarget;

	// Ground location of the attack-ground command being executed; re-issued after an internal pack-rotate-deploy
	// because an attack-ground order has no target actor to resume on.
	UPROPERTY()
	FVector M_ActiveAttackGroundLocation = FVector::ZeroVector;


	UPROPERTY()
	bool bM_AreCrewAttachedForRotation = false;

	// Prevents repeatedly issuing identical move orders while staying in the same deploy cycle.
	UPROPERTY()
	bool bM_HasIssuedCrewPositionMovesForCurrentDeploy = false;

	// Target location used to push guard final positions slightly farther forward during engage repositioning.
	UPROPERTY()
	FVector M_GuardEngageFlowTargetLocation = FVector::ZeroVector;

	UPROPERTY()
	bool bM_HasGuardEngageFlowTargetLocation = false;

	// Cached fallback move location for out-of-range reposition retries when pushed movement fails.
	UPROPERTY()
	FVector M_CachedOutOfRangeMoveLocation = FVector::ZeroVector;

	UPROPERTY()
	bool bM_HasCachedOutOfRangeMoveLocation = false;

	// Tracks internal reposition flow used by team-weapon out-of-range attack handling.
	UPROPERTY()
	bool bM_HasInternalOutOfRangeReposition = false;

	UPROPERTY()
	bool bM_IsTeamWeaponAbandoned = false;

	UPROPERTY()
	TWeakObjectPtr<UTowedActorComponent> M_TowedActorComponent;

	UPROPERTY()
	FTeamWeaponDigInCardState M_DigInCardState;

	UPROPERTY()
	bool bM_ShouldExecuteDigInAfterDeploy = false;

	UPROPERTY()
	bool bM_ShouldUseMapSetupControllerData = false;

	UPROPERTY()
	bool bM_IsShuttingDown = false;
	bool bM_WasClientCrew = false;

	static const FString M_AbandoningAnimatedText;
};
