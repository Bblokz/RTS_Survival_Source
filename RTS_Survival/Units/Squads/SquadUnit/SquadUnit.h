// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once
#include "CoreMinimal.h"
#include "RTS_Survival/Units/Squads/Net/RTSNetSoldierState.h"
#include "NiagaraSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/GameUI/ActionUI/ActionUIManager/ActionUIManager.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpCharacterObjectsMaster.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitUnstartedMove.h"
#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceInterface/ExperienceInterface.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitRagdoll.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitEmplacementOperation.h"
#include "SquadUnit.generated.h"

struct FRTSCombatCoverThreats;

class UClimbableRuinSubsystem;
class USquadUnitSpatialVoiceLinePlayer;
class UCargo;
class URTSCoverFinderWorldSubsystem;
enum class ERTSNavAgents : uint8;
class URTSSquadUnitOptimizer;
class URepairComponent;
class UMedicComponent;
class UFowComp;
class AScavengeableObject;
class UScavengerComponent;
enum class EWeaponName : uint32;
enum class ESquadIdleAnimationPose : uint8;
enum class ESquadCoverAnimAction : uint8;
enum class ESquadCoverSprayStance : uint8;
struct FSquadUnitCoverLocalOffset;
class AWeaponPickup;
class USecondaryWeapon;
class AInfantryWeaponMaster;
class UInfantryStressBehaviour;
class RTS_SURVIVAL_API UWeaponState;
class USquadUnitAnimInstance;
class AAISquadUnit;
class ASquadController;
enum class EAbilityID : uint8;

USTRUCT(BlueprintType)
struct FSquadUnitHealthResistanceOverwrite
{
	GENERATED_BODY()
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category ="Resistance")
	EResistancePresetType ResistancePresetType = EResistancePresetType::None;
	// Gets multiplied with the health provided by the squad.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category ="Resistance")
	float HealthMlt = 1.0;
};

/**
 * @brief Represents a patrol state for a squad unit.
 */
USTRUCT()
struct FSquadUnitPatrol
{
	GENERATED_BODY()

	/** Whether the patrol end is active. */
	bool bIsToEndPatrolActive;

	/** The starting location of the patrol. */
	FVector PatrolStartLocation;

	/** The ending location of the patrol. */
	FVector PatrolEndLocation;
};

/** The unit-local lifecycle of an assigned cover point. */
UENUM(BlueprintType)
enum class ESquadUnitCoverState : uint8
{
	None UMETA(DisplayName = "None"),
	Assigned UMETA(DisplayName = "Assigned"),
	MovingToCover UMETA(DisplayName = "Moving To Cover"),
	EnteringCover UMETA(DisplayName = "Entering Cover"),
	Protected UMETA(DisplayName = "Protected"),
	Exposed UMETA(DisplayName = "Exposed"),
	LeavingCover UMETA(DisplayName = "Leaving Cover")
};

/** The tactical reason for using cover, kept separate from the unit's active command. */
UENUM(BlueprintType)
enum class ESquadUnitCoverUseReason : uint8
{
	None UMETA(DisplayName = "None"),
	Attack UMETA(DisplayName = "Attack"),
	AfterMoveCommand UMETA(DisplayName = "After Move Command")
};

/**
 * @brief Stores the cover assignment and lifecycle without owning movement or command execution.
 * The copied point remains a snapshot that the future cover integration must revalidate before use.
 */
USTRUCT(BlueprintType)
struct FSquadUnitCoverRuntimeState
{
	GENERATED_BODY()

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Cover")
	ESquadUnitCoverState State = ESquadUnitCoverState::None;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Cover")
	ESquadUnitCoverUseReason UseReason = ESquadUnitCoverUseReason::None;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Cover")
	FRTSCoverPoint AssignedCoverPoint;

	bool GetHasAssignment() const;
	bool GetIsOccupyingCover() const;
	void Reset();
};

/**
 * @brief Notices a soldier that keeps circling its player-planned destination instead of arriving.
 * Planned destinations sit much closer together than the squad's default spread, and a running unit that is
 * nudged off line next to its goal cannot turn tightly enough to reach it.
 */
USTRUCT()
struct FSquadUnitPlannedMoveWatch
{
	GENERATED_BODY()

	// World time at which the unit first got close to its destination while still walking; negative when not close.
	float NearGoalSinceWorldSeconds = -1.0f;

	// The unit is stopped and sent again once; if it still does not arrive it finishes its move where it stands.
	bool bHasRestartedFromStandstill = false;

	// A unit that could not start walking keeps trying until this world time, then finishes where it stands.
	float StartRetryDeadlineWorldSeconds = -1.0f;

	// The unplanned walk that the near-goal time belongs to; 0 when the unit is not on the last stretch of one.
	uint32 WatchedRequestId = 0;

	/**
	 * @brief Off screen a soldier steps over his goal back and forth. Upstairs that can take him over the last steps of the stairs
	 * and back; the time runs on there, but only from the open floor can his walk be ended.
	 * @param bIsNear Whether he walks close to the goal, on its floor.
	 * @param bIsBehindRailing Whether a stairs railing is between him and the goal at this moment.
	 * @param AllowedSeconds A walk straight in is over within this time.
	 * @return Whether he should have arrived by now.
	 */
	bool NoteNearGoal(bool bIsNear, bool bIsBehindRailing, float NowSeconds, float AllowedSeconds);
};

/**
 * @brief Moves the capsule onto a known cover location over a few frames instead of popping it there.
 * Lines the unit up before an enter clip and absorbs whatever a root-motion clip left over at its end.
 */
USTRUCT()
struct FSquadUnitCoverCapsuleSlide
{
	GENERATED_BODY()

	FVector StartLocation = FVector::ZeroVector;

	FVector TargetLocation = FVector::ZeroVector;

	float DurationSeconds = 0.0f;

	float ElapsedSeconds = 0.0f;

	FTimerHandle TimerHandle;

	bool bIsActive = false;
};

/**
 * @brief A slide, roll or similar root-motion move that finishes a run to crouch or prone cover.
 * The unit watches its run and starts the move at the distance the clip travels, so it ends on the cover point.
 */
USTRUCT()
struct FSquadUnitCoverApproachMoveState
{
	GENERATED_BODY()

	// Which of the animation Blueprint's approach moves this cover assignment wants; INDEX_NONE for none.
	int32 MoveIndex = INDEX_NONE;

	// Past this time the move is treated as over, for a mesh that is not rendered and does not advance it.
	float DeadlineWorldSeconds = 0.0f;

	FTimerHandle WatchTimerHandle;

	// The chance is rolled once per cover assignment, not on every restart of the walk.
	bool bHasRolledChance = false;

	bool bIsPlaying = false;

	// Set once a move carried the unit onto its point; the enter montage is skipped then.
	bool bArrivedByMove = false;

	// The move took the place of the unit's walk for its squad's move order. Whoever ends the move, or the
	// cover assignment under it, then reports the order done for this unit.
	bool bReplacedMoveCommandWalk = false;

	// Movement tick interval the unit had before the move; the move itself needs a tick every frame.
	float MovementTickIntervalBeforeMove = 0.0f;
};

/** What a stressed soldier is doing; None when he is not stressed. */
enum class ESquadUnitStressPhase : uint8
{
	None,
	// First half: blind fire from the cover he was in when the stress started.
	SprayingFromCover,
	// Running, faster than usual, to cover further from his enemy.
	RelocatingToFartherCover,
	// Blind fire again, from the new cover or from the old one when none was found.
	SprayingFromNewCover
};

/**
 * @brief A soldier's stress: the meter that fills as he loses health quickly, and the state of the stress
 * it sets off. Only a stressed soldier is ticked for it, by the cover subsystem.
 */
USTRUCT()
struct FSquadUnitStressState
{
	GENERATED_BODY()

	ESquadUnitStressPhase Phase = ESquadUnitStressPhase::None;

	// Part of his maximum health lost recently. It drains by one stress tolerance per health loss window, so
	// only health lost faster than that fills it; reaching the tolerance sets the stress off.
	float RecentHealthLossFraction = 0.0f;
	float LastHealthLossWorldSeconds = 0.0f;

	// When the soldier leaves his cover for one further away, when the stress is over, and until when he
	// cannot get stressed again after that.
	float RelocateWorldSeconds = 0.0f;
	float EndWorldSeconds = 0.0f;
	float ImmuneUntilWorldSeconds = 0.0f;

	// What the stress made of his movement; undone only while it is still exactly this, so a movement
	// behaviour that changed his speed in the meantime is left alone.
	float StressedMaxWalkSpeed = 0.0f;
	float StressedMaxAcceleration = 0.0f;
	float AppliedSpeedMultiplier = 1.0f;

	// The weapon side of the stress; borrowed from the cover subsystem for as long as he is stressed.
	UPROPERTY()
	TObjectPtr<UInfantryStressBehaviour> Behaviour = nullptr;
};

/**
 * @brief Stops the walk to cover from stalling with the weapon lowered.
 * Deadlines are world times; the flags track which recovery steps the current assignment already used.
 */
USTRUCT()
struct FSquadUnitCoverMoveGuard
{
	GENERATED_BODY()

	// No new cover search starts before this time, so failed or just-cancelled searches cannot repeat every update.
	float NextSearchWorldSeconds = 0.0f;

	// The unit is walking to this cover point as its part of its squad's move order. That walk is the approach:
	// the cover layer starts none of its own, and takes the point the moment the order's walk ends.
	bool bWalkBelongsToMoveCommand = false;

	// Past this time the current step (walk to cover or pose hand-over) is retried or abandoned.
	float StepDeadlineWorldSeconds = 0.0f;

	// A unit circling its point is stopped and sent again once before the point is reported unreachable.
	bool bHasRestartedApproach = false;

	// The point this unit last left because it could not engage its target from there, and until when it is
	// skipped. Without this a unit whose target flickers walks back into the same point again and again.
	int64 RejectedPointId = 0;
	float RejectedPointExpiryWorldSeconds = 0.0f;

	// When the current point was assigned; a unit holds a point for a while before it may trade it for a better one.
	float AssignedWorldSeconds = 0.0f;

	// A unit in cover compares its point with the ones around it no earlier than this.
	float NextCombatEvaluationWorldSeconds = 0.0f;

	// Since when the occupied point has been useless against the unit's target; negative while it is usable.
	// The unit waits out short spells of this instead of leaving for the open on every target change.
	float InvalidTargetSinceWorldSeconds = -1.0f;

	// While waiting, the point is only tested against the target again from this time on.
	float NextInvalidTargetRecheckWorldSeconds = 0.0f;

	// Until this time the unit's weapon is reloading; a unit in cover does not expose itself before then.
	float ReloadEndWorldSeconds = 0.0f;

	// The unit holds its point on a cover socket off the navmesh, with its movement switched off so it keeps
	// the socket's exact place and height. Leaving the point puts it back on the point's navmesh location.
	bool bIsSnappedToCoverSocket = false;

	// Since when a stepped-out unit has had nothing it can shoot at from there; negative while it has a target.
	// It holds its firing position for a moment instead of stepping back and out again on every target change.
	float ExposedWithoutTargetSinceWorldSeconds = -1.0f;

	// A unit that stepped back behind standing cover does not step out again before this time.
	float EarliestExposeWorldSeconds = 0.0f;

	// Since when the cover scans have no longer listed the unit's point; negative while it is listed.
	float PointUnpublishedSinceWorldSeconds = -1.0f;
};

/**
 * @brief Represents a squad unit in the game.
 *
 * Cover is tracked as a subordinate tactical state in M_CoverRuntimeState and never replaces M_ActiveCommand.
 * SetCoverAssignment records the selected point and whether it supports an attack or follows a move command.
 * SetCoverState then advances the unit through movement, entry, protection, exposure, and exit without reporting
 * command completion. ClearCoverState removes the assignment. URTSCoverFinderWorldSubsystem calls
 * UpdateAutomaticCover on a staggered schedule; that update finds, reserves, walks to, and validates cover while the
 * unit is idle or attacking a target already in range, and any commanded movement cancels it.
 */
UCLASS()
class RTS_SURVIVAL_API ASquadUnit : public ACharacterObjectsMaster, public IExperienceProvider,
                                    public IRTSNavAgentInterface, public IAimOffsetProvider
{
	GENERATED_BODY()
	friend struct FRTSFacetReadback;
	friend struct FRTSGarrison;

	friend class ASquadController;
	friend struct FPDMergeOrdersTestAccess;
	void RetireForPDMerge();
	// Shipping global ability test runner (RTS_WITH_ALL_GLOBAL_ABILITIES): reads the controller pointer.
	friend struct FAllGlobalAbilitiesTestAccess;
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
	friend struct FSquadAdvanceDiagnosticAccess;
#endif
	friend class ATeamWeaponController;
	// To call the movement functions.
	friend class URepairComponent;
	friend class UScavengerComponent;
	// to call on Squad unit spawned.
	friend class USquadReinforcementComponent;
	// for weapon swapping.
	friend struct FSquadWeaponSwitch;
	// for changing the way the weapon of this unit behaves when an aim ability is active.
	friend class USquadAimAbilityComponent;
	friend class URTSCoverFinderWorldSubsystem;
	// To walk the unit to its patients and to hold it there while it heals.
	friend class UMedicComponent;
	// Holds the bailed-out tank crew hidden while their look-alikes climb out, then reveals each where his ended.
	friend class UVehicleCrewEscapeSubsystem;
#if RTS_WITH_MAP_TESTS
	// Times the private steps of a soldier's stress one by one.
	friend struct FCoverStressPerfScenario;
#endif

public:
	ASquadUnit(const FObjectInitializer& ObjectInitializer);

	virtual bool GetIsUnitIdle() const;
	bool GetIsUnitInCombat( )const;

	const FSquadUnitCoverRuntimeState& GetCoverRuntimeState() const { return M_CoverRuntimeState; }

	/**
	 * @brief Makes this soldier the crew of an emplacement he holds a cover socket at, such as a trench position:
	 * his own weapon stays down and out of sight, and he stands up or ducks as the emplacement asks instead of
	 * judging the cover against his own target. Null lets him go back to using the point as plain cover.
	 */
	void SetOperatedEmplacement(AActor* Emplacement);
	AActor* GetOperatedEmplacement() const { return M_EmplacementOperation.Emplacement.Get(); }
	bool GetIsOperatingEmplacement() const { return M_EmplacementOperation.Emplacement.IsValid(); }

	/** @return Whether he let an emplacement go for his squad's attack ground order and may not crew one while it lasts. */
	bool GetIsEmplacementRefusedForOrder() const;

	/**
	 * @brief Lets an emplacement he starts to crew take over his squad's attack ground order.
	 * @param OutGroundLocation The ordered ground.
	 * @return False when he has no attack ground order, also while he walks closer for one.
	 */
	bool GetActiveAttackGroundLocation(FVector& OutGroundLocation) const;

	/**
	 * @brief Sends the soldier from where he stands or holds cover to one cover point, such as the spot behind an
	 * unmanned trench position of his side.
	 * @param PointId A published cover point, see URTSCoverFinderWorldSubsystem.
	 * @return False when the point is taken or gone, or he may not take cover by himself right now.
	 */
	bool TryMoveToCoverPoint(const int64 PointId);

	/** @brief The emplacement has something to shoot at: its soldier stands up to the gun; without, he ducks. */
	void SetEmplacementWantsOperatorStanding(const bool bWantsOperatorStanding);

	/** @return Whether the soldier is placed on the cover socket at this spot (not walking to it or leaving it). */
	bool GetIsHoldingCoverSocketAt(const FVector& SocketLocation) const;

	/**
	 * @brief Puts the crew of an emplacement at its gun and keeps him there, standing or ducked, until the
	 * emplacement lets him go; the cover logic then places him there instead of on his cover point.
	 * @param FeetLocation Where his feet go.
	 * @param Yaw Where he looks.
	 */
	void SetEmplacementOperatorPlace(const FVector& FeetLocation, const float Yaw);

	/**
	 * @brief Lets a squad that closes range for an attack order leave behind the units that do not need to move.
	 * One unit out of range moves the whole squad, which used to pull every other unit out of its position too,
	 * so a short-ranged unit kept walking the riflemen forward.
	 * @return True when this unit's own weapon has the ordered target in range, in cover or in the open.
	 */
	bool GetMayKeepFiringWhileSquadClosesRange() const;

	/**
	 * @brief The squad's order to enter cover: reserves the best free point nearby and starts the walk to it.
	 * @return True when the unit holds or is walking to a point; false when it has to stay where it is.
	 */
	bool TryEnterNearbyCoverOnOrder();

	/** @return True from the moment a point is assigned until the unit has taken its place behind it. */
	bool GetIsOnItsWayIntoCover() const;
	bool GetHasCoverAssignment() const { return M_CoverRuntimeState.GetHasAssignment(); }
	bool GetIsOccupyingCover() const { return M_CoverRuntimeState.GetIsOccupyingCover(); }
	EAbilityID GetActiveCommand() const { return M_ActiveCommand; }
	float GetMarchSpeedMultiplier() const { return MarchSpeedMultiplier; }

	/**
	 * @brief Lets cover selection test the firing lane from where this unit's expose animation really ends.
	 * @param CoverPoint Standing point being evaluated; crouch points have no exposed step.
	 * @param DefaultWorldOffset Step to use when the unit has no expose montage for that side.
	 * @return World-space offset from the cover point to the exposed capsule position.
	 */
	FVector GetStandingCoverExposedWorldOffset(
		const FRTSCoverPoint& CoverPoint,
		const FVector& DefaultWorldOffset) const;

	/**
	 * @brief Measures how far a resting unit is from where the cover logic believes it stands.
	 * @param OutErrorCentimeters Horizontal distance between the capsule and its expected cover location.
	 * @return False while the unit is moving, sliding, or playing a cover transition.
	 */
	bool TryGetSettledCoverCapsuleError(float& OutErrorCentimeters) const;

	/**
	 * @brief For tests: tells whether a unit in cover would hit its own cover when it fires.
	 * @param CoverSubsystem Cover service that resolves the assigned point's cover object.
	 * @return True when the unit occupies cover made by an object that is not an enemy's, and its weapon does
	 * not fire through that object.
	 */
	bool GetWouldShootOwnCover(const URTSCoverFinderWorldSubsystem& CoverSubsystem) const;

	// Lets cover selection skip the point this unit just gave up because its target could not be engaged from it.
	bool GetIsCoverPointRejectedForTarget(int64 PointId) const;

	// A soldier that holds his trench whatever his target does must have targets he can fire at from it, so his
	// weapon passes over enemies outside the trench's firing arc. Always true outside a trench.
	bool GetCanAutoTargetFromHeldCover(const FVector& TargetLocation) const;

	/**
	 * @brief Stores where the player's move preview put this soldier, after its squad issued the move.
	 * A planned cover point is taken on arrival; a planned open position is held instead of wandering to cover.
	 * @param PlannedPosition Position from the squads-only move preview.
	 */
	void SetPlayerPlannedPosition(const FSquadUnitPlannedPosition& PlannedPosition);
	const FSquadUnitPlannedPosition& GetPlayerPlannedPosition() const { return M_PlayerPlannedPosition; }

	/**
	 * @return Where this soldier should stop walking for a planned position: the spot its enter animation
	 * starts from for cover, the position itself otherwise.
	 */
	FVector GetArrivalLocationForPlannedPosition(const FSquadUnitPlannedPosition& PlannedPosition) const;

	/**
	 * @brief Records a tactical cover assignment without replacing or completing the active command.
	 * @param CoverPoint Immutable snapshot supplied by the future cover-selection integration.
	 * @param UseReason Why the unit should use this point while its main command continues independently.
	 * @return True when the assignment was accepted.
	 */
	bool SetCoverAssignment(const FRTSCoverPoint& CoverPoint, ESquadUnitCoverUseReason UseReason);

	/**
	 * @brief Advances only the unit-local cover lifecycle and never changes the active command.
	 * @param NewState New lifecycle state; None clears the complete cover assignment.
	 * @return True when the state change was accepted.
	 */
	bool SetCoverState(ESquadUnitCoverState NewState);

	void ClearCoverState();
	
	/** Gets the scavenger component */
	URepairComponent* GetRepairComponent() const { return M_RepairComponent; }

	/** @return The medic component of a unit that heals allied squad units; nullptr for any other unit. */
	UMedicComponent* GetMedicComponent() const { return M_MedicComponent; }

	// True while this unit's squad sits inside a vehicle or another cargo holder.
	bool GetIsSquadInsideCargo() const;

#if RTS_WITH_MAP_TESTS
	// Test-only: turns a unit of any class into a medic, for maps that have no medic unit placed on them.
	UMedicComponent* Debug_AddMedicComponent();
#endif

	inline AInfantryWeaponMaster* GetInfantryWeapon() const { return M_InfantryWeapon; }

	/** @return Whether the requested Merge walk has a complete path or has reached its goal. */
	bool MoveForPDMerge(const FVector& Goal);
	void HoldPDMergePosition();
	void EndPDMergeMovement();

	// Stops a pending OnSquadSpawned placement, so a unit placed by other means (a parachute drop) is not
	// teleported back to its spawn grid point.
	void CancelPendingSpawnPlacement();

	/**
	 * @brief Between these calls the soldier waits for his jump or hangs under his parachute: a planned move is kept
	 * instead of walked, and starts from where he stands when he has landed. Ending it twice does nothing.
	 */
	void BeginParachuteDrop();
	void EndParachuteDrop();
	bool GetIsInParachuteDrop() const { return bM_IsInParachuteDrop; }
	/** How often he was put beside his squad because he found no path from where he stood (tests). */
	int32 GetTimesPlacedNearMates() const { return M_TimesPlacedNearMates; }

	/**
	 * @param OutDestination Where this soldier will walk once he is down.
	 * @return False when he is not in a parachute drop or has no move order.
	 */
	bool TryGetMoveDestinationAfterLanding(FVector& OutDestination) const;
	inline  USquadUnitAnimInstance * GetAnimBP_SquadUnit() const { return AnimBp_SquadUnit; }

	// Ovewrites if an enum was set to do so.
	void OnSquadInitsData_OverwriteArmorAndResistance(const float MyMaxHealth) const;

	// Called when we enter or exit cargo.
	void OnUnitEnteredLeftCargo(UCargo* CargoComponentEntered, const bool bEnteredCargo) const;

	/**
	 * @brief Takes the soldier's model out of sight in a closed vehicle (UCargo::GetHidesUnitsInside); he stays a unit.
	 * @param bIsHidden False brings back exactly what this hid; safe to call when nothing was hidden.
	 */
	void SetIsHiddenInCargo(const bool bIsHidden);
	void PlaySpatialVoiceLine(const ERTSVoiceLine VoiceLineType, const bool bIgnorePlayerCooldown) const;
	
	/**
	 * @brief Moves the unit to the provided location using pathfinding on its own controller.
	 * @param MoveToLocation The target location to move to.
	 * @param AbilityToMoveFor
	 * @post The active ability ID is set to IdMoveTo.
	 */
	void ExecuteMoveToSelfPathFinding(const FVector& MoveToLocation, const EAbilityID AbilityToMoveFor,
	                                  bool bUsePathfinding = true);

	int32 GetOwningPlayer() const;
	// Used on the evasion components; is this unit not already evading and not active in any ability of its squad controller?
	// Then the evasion component can order it to move out of the way.
	bool GetIsSquadUnitIdleAndNotEvading() const;

	// True while the AI controller is still moving this unit along a path, whatever ability issued the move.
	bool GetIsPathFollowingActive() const;

	// Does not trigger any logic on the squad controller, simply strafes to the location.
	void MoveToEvasionLocation(const FVector& EvasionLocation);

	// ---------------- Run over by hostile vehicles (URTSVehicleCrushSubsystem) ----------------

	/** @return Whether a hostile hull can roll over this soldier: alive on the ground, not riding, hidden or a machine. */
	bool GetCanBeRunOver() const;
	/**
	 * @brief Kills this soldier under a vehicle: own scream and crush blood instead of the regular death line and blood.
	 * @param Vehicle The hull that ran him over.
	 * @param DriveDirection Ground direction the hull drives in; the body and the blood follow it.
	 * @param bMayScream False when other soldiers under the same hull already screamed this second.
	 */
	void OnRunOverByVehicle(AActor* Vehicle, const FVector& DriveDirection, bool bMayScream);
	/**
	 * @brief The floor under him is gone: he screams and falls to his death (SquadUnitFallDeath.cpp).
	 * @param PushDirection Ground direction that his body is nudged in.
	 * @param bMayScream False when others that fall with him already screamed.
	 */
	void FallToDeath(const FVector& PushDirection, bool bMayScream);
	/**
	 * @brief Runs to a spot out of a vehicle's path without touching his or his squad's command.
	 * Only a soldier that stands still does this: a soldier already walking would abort a move his squad waits for.
	 * @param DodgeLocation Wanted spot; projected onto the navmesh.
	 * @return True when the move started.
	 */
	bool TryDodgeVehicle(const FVector& DodgeLocation);
	// Called by the CargoSquad component once the unit has entered cargo to ensure it will not move 
	void Force_TerminateMovement();
	/** 
	 * @return The squad controller of this unit, if valid; otherwise, nullptr.
	 */
	TObjectPtr<ASquadController> GetSquadControllerChecked() const;
	// Quiet: a soldier has no squad controller yet while its squad is still spawning it (SpawnActor runs first).
	bool GetHasSquadController() const { return IsValid(M_SquadController); }
	/** 
	 * @return The AI controller class of this unit, if valid; otherwise, attempts to repair it.
	 * Returns nullptr if repairs fail.
	 */
	TObjectPtr<AAISquadUnit> GetAISquadUnitChecked();
	/** 
	 * Sets the squad controller for this unit.
	 * @param SquadController The new squad controller.
	 */
	virtual void SetSquadController(ASquadController* SquadController);
	/**
	 * @brief Marks this soldier as a client's puppet of a soldier of the host (networked match): the state
	 * channel moves it and removes it with the host's roster, and its end is no death of the squad.
	 */
	void SetIsHostDrivenPuppet(const bool bIsPuppet) { bM_IsHostDrivenPuppet = bIsPuppet; }
	bool GetIsHostDrivenPuppet() const { return bM_IsHostDrivenPuppet; }
	int32 NetCopy_ReadCombatState(uint8 Out[5], bool bPresentationTarget = false) const;
	/**
	 * @brief Apply the host's choices without running the soldier's command logic.
	 * @param Bytes SoldierState body.
	 * @param Size Available bytes.
	 * @param LateSeconds Render time past the sample.
	 */
	void NetCopy_ApplyCombatState(const uint8* Bytes, int32 Size, float LateSeconds);
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;
	/**
	 * @brief Keep reordered bursts from firing through the previous child actor.
	 * @param Revision Host weapon facet version.
	 * @param Bytes UTF-8 class path.
	 */
	void NetCopy_ApplyWeapon(uint16 Revision, TConstArrayView<uint8> Bytes);
	uint16 NetCopy_WeaponRevision() const;
	bool NetCopy_BeginPoseLook(uint32 Stamp);
	void NetCopy_WakePose() { M_NetVisual.bDirty = true; }
	void NetCopy_SetParachute(TConstArrayView<uint8> Bytes);
	void NetCopy_ShowCanopy(bool bShow);
	void NetCopy_UpdateSeat();
	friend struct FRTSNetSoldierPresentation;
	friend class FRTSNetSoldierPresentationTest;
	const FRTSNetSoldierTarget& NetCopy_LastCombatState() const { return M_NetCombat; }
	void NetCopy_SetThrowing(const bool bThrowing);
	void NetCopy_SetKnocked(const bool bKnocked);
	bool NetCopy_IsSeated() const { return M_NetCombat.Activity == ERTSNetInfantryActivity::Seated; }
	/** 
	 * @return The weapon state of this unit's infantry weapon, if valid; otherwise, nullptr.
	 */
	UWeaponState* GetWeaponState() const;
	/** 
	 * @brief Returns whether the unit has a secondary weapon stored already
	 * @param OutIsSecondaryWpCompValid Whether the secondary weapon component is valid.
	 */
	bool GetHasSecondaryWeapon(bool& OutIsSecondaryWpCompValid);
	/** @return The socket to attach the secondary weapon mesh to. */
	FName GetSecondaryWeaponSocketName() const { return SecondaryWeaponSocketName; }
	virtual void OnSpecificTargetInRange();
	virtual void OnSpecificTargetOutOfRange(const FVector& TargetLocation);
	virtual void OnSpecificTargetDestroyedOrInvisible();
	// IExperienceProvider interface
	virtual int32 GetExperienceWorth() const override final { return M_ExperienceWorth; };
	virtual ERTSNavAgents GetRTSNavAgentType() const override;
	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;
	void OnWeaponKilledTarget(AActor* KilledActor) const;
	void OnWeaponFire();
	/**
	 * @brief Starts the reload animation; a unit that is exposed from its cover first ducks back behind it
	 * and stays there until the reload is over.
	 * @param ReloadTime How long the weapon takes to reload.
	 */
	void OnWeaponReloadStarted(float ReloadTime);

	// True while a unit in cover stays down because its weapon is reloading.
	bool GetIsReloadingInCover() const;

	// Passes the unit's speed to its animation instance, which turns it into the movement state and the walk
	// and run play rates. Called once a frame by the squad controller for every soldier of its squad.
	void UpdateAnimationStateFromVelocity();

	/** @return Where a path for this soldier has to start: on the navmesh, also while he holds a cover socket off it. */
	FVector GetPathStartLocation() const;

	// Stress: a soldier in cover that loses health faster than his squad's stress tolerance sprays blind fire,
	// runs for cover further from his enemy and sprays again, for the stress duration of the cover settings.
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
	                         AController* EventInstigator, AActor* DamageCauser) override;
	/** @return False for creatures: they do not lie down, scream or bleed and leave no soldier's corpse. */
	virtual bool GetIsHumanSoldier() const { return true; }
	bool GetIsStressed() const { return M_Stress.Phase != ESquadUnitStressPhase::None; }
	const FSquadUnitStressState& GetStressState() const { return M_Stress; }

	/**
	 * @brief Suppression, driven by UBehSquadSuppressed on the squad: the soldier lies down where he is and neither
	 * moves nor fires until every source that suppressed him has let go. Cover and stress he was in end; a soldier
	 * in a trench or on a team weapon stays where he is and only stops firing.
	 * @param Source Owner of this suppression; also the source of the weapon's fire restriction.
	 */
	void BeginSuppression(UObject* Source);

	/** Called while suppressed: stops the soldier and lies him back down when he was still moving or stood up. */
	void MaintainSuppression();

	/**
	 * @brief Lets go of one source's suppression; once none is left the soldier gets up and may fire again.
	 * @param Source The source given to BeginSuppression.
	 * @param bStandUpInPlace True plays the stand-up clip; false stands him up at once, for a squad that resumes an
	 * order and would otherwise slide along the ground while the clip plays.
	 */
	void EndSuppression(UObject* Source, bool bStandUpInPlace);

	bool GetIsSuppressed() const;
	// @return True when suppression leaves his pose alone: in a trench, at an emplacement or crewing a team weapon.
	bool GetStaysInPlaceWhenSuppressed() const;
	const FSquadUnitRagdoll& GetRagdollSettings() const { return M_RagdollSettings; }
	void OnProjectileHit(const bool bBounced);

	/** 
	 * @return True if the infantry weapon is valid; otherwise, false.
	 */
	bool GetIsValidWeapon() const;

	void SetNoDeathVoiceLineOnDeath();

	UScavengerComponent* GetScavengerComponent() const { return M_ScavengerComponent; }

	/**
	 * @brief Multiplies the walk speed and acceleration for an effect that takes itself out again later, such as a
	 * retreat or sprint behaviour; the inverse factors take it out. Effects that overlap each undo only their own
	 * part, in any order.
	 * @param WalkSpeedScale Factor on the max walk speed, above zero.
	 * @param AccelerationScale Factor on the max acceleration, above zero.
	 */
	void ScaleMovementSpeed(float WalkSpeedScale, float AccelerationScale);

	/**
	 * @brief Sets the walk speed and acceleration the soldier has without any effect on him. The effects that are
	 * active (retreat, sprint, march, stress) stay applied on top.
	 * @param BaseMaxWalkSpeed Walk speed without effects, in cm/s.
	 * @param BaseMaxAcceleration Acceleration without effects.
	 */
	void SetBaseMovementSpeed(float BaseMaxWalkSpeed, float BaseMaxAcceleration);

	/** @brief Lasting change of the walk speed without effects, such as a veterancy bonus. */
	void ScaleBaseWalkSpeed(float WalkSpeedScale);

	/**
	 * @brief Holds the walk speed at a fixed value, for a crew that pushes its gun. Effects and base speed changes
	 * that come or go in the meantime leave the fixed speed alone; ClearWalkSpeedOverride puts back the speed
	 * that the base speed and the then active effects give.
	 * @param FixedMaxWalkSpeed Walk speed to hold, in cm/s, above zero.
	 */
	void SetWalkSpeedOverride(float FixedMaxWalkSpeed);

	/** @brief Ends SetWalkSpeedOverride; does nothing when no fixed walk speed is held. */
	void ClearWalkSpeedOverride();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BeginDestroy() override;
	/**
	 * @brief Called by the engine's KillZ check (see URTSKillZSubsystem) once the unit has fallen through the world.
	 * Puts it back on the ground instead of the engine's plain Destroy, which would skip the death path; a unit with
	 * nowhere to stand, or one that keeps falling, dies the normal way.
	 */
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;

	// Times this soldier was put back on the ground after falling through the world.
	int32 M_FellOutOfWorldRecoveries = 0;

	/** @return True if the squad controller is valid; derived standalone units may make absence non-reporting. */
	virtual bool GetIsValidSquadController() const;

	/** @return Whether the tactical cover update may start a new automatic cover search. */
	virtual bool GetCanUseAutomaticCover() const;

	/** @return Whether an assigned automatic cover point may continue to be occupied. */
	virtual bool GetMayKeepAutomaticCover() const;

	/** @return Whether infantry stress may replace the currently assigned cover point. */
	virtual bool GetMayRelocateFromCoverForStress() const;

	/** @return Whether cover reevaluation must preserve the currently assigned point. */
	virtual bool GetIsSquadOnHoldPosition() const;

	/** @return True when the nearest free cover point was reserved and movement to it started. */
	bool TryEnterNearestCover();

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category ="Resistance")
	FSquadUnitHealthResistanceOverwrite OverwriteUnitArmorAndResistance;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "PhysicalMaterials")
	UPhysicalMaterial* PhysicalMaterialOverride;
	
	/** Settings and logic for ragdoll behaviour when this unit dies. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Ragdoll")
	FSquadUnitRagdoll M_RagdollSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="AimOffset")
	TArray<FVector> AimOffsetPoints = {
		FVector(0, 0, 33), FVector(0, 0, 60),
		FVector(0, 0, 80)
	};

	// Defines which version of ANavData (Different instances of RecastNavMesh) this pawn can use.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	ERTSNavAgents NavAgentType = ERTSNavAgents::Character;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Reference")
	TObjectPtr<UFowComp> FowComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Components")
	USquadUnitSpatialVoiceLinePlayer* SpatialVoiceLinePlayer;

	bool GetIsValidSpatialVoiceLinePlayer() const;

	// Used to affect navmesh when stationary.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly, Category = "Components")
	URTSNavCollision* RTSNavCollision;

	void OnSquadSpawned(const bool bSetDisabled, const float TimeNotSelectable, const FVector& SquadUnitLocation);
	// Pre-spawned at a trainer: hidden, no collision, unselectable and frozen in place (without collision a moving
	// character falls through the ground) until OnSquadSpawned(false) places and releases it.
	void HoldHiddenForTraining();
	virtual void StrafeToLocation(const FVector& StrafeLocation);

	// setup RTS comp, AI controller and Squad Anim instance.
	virtual void PostInitializeComponents() override;
	/** @brief Initializes the Scavenger component with owner. */
	void PostInitializeComp_InitScavengerComponent();
	void PostInitializeComp_SetupSpatialVoiceLinePlayer();
	/** @brief Initialzies the Repair component with owner. */
	void PostInitializeComp_InitRepairComponent();
	/** @brief Initializes the Medic component with owner, for units that have one. */
	void PostInitializeComp_InitMedicComponent();
	/** @brief Initializes the Secondary weapon with owner. */
	void PostInitializeComp_InitSecondaryWeapon();
	/** @brief Sets the collision for the infantry capsule component. */
	void PostInitializeComp_SetupInfantryCapsuleCollision() const;

	// Turns off receive decals on every skeletal mesh component of this unit (body, head, gear).
	void PostInitializeComp_DisableDecalsOnSkeletalMeshes();
	/** @brief Sets the M_AISquadUnit reference, may spawn a controller if none is found. */
	void PostInitializeComp_SetupAISquadUnit();
	/** @brief Initializes the ANimBP_SquadUnit reference. If a valid one is found we set the reference to our mesh on it. */
	void PostInitializeComp_SetupAnimBP();

	/** Moves the unit along the provided path. */
	void ExecuteMoveAlongPath(const FNavPathSharedPtr& Path, const EAbilityID AbilityToMoveFor);

	/**
	 * @brief Stops the current movement command and sets the active ability ID to Idle.
	 */
	virtual void TerminateMovementCommand();

	virtual void TerminateMovementCommandDoNotKillVelocity();

	/**
	 * @brief Moves the unit to the provided location and binds OnMoveCompleted to the MoveToLocation.
	 * @note This function does not alter the active ability ID.
	 * @param MoveToLocation The target location to move to.
	 * @param bUsePathfinding Whether to path find to the location or move directly.
	 * @param MoveContext
	 */
	void MoveToAndBindOnCompleted(const FVector& MoveToLocation, bool bUsePathfinding = true,
	                              const EAbilityID MoveContext = {});

	void MoveToActorAndBindOnCompleted(
		AActor* TargetActor,
		float AcceptanceRadius,
		EAbilityID AbilityToMoveFor);

	/**
	 * @brief Commands the unit to attack a specified target.
	 * @param TargetActor The target actor to attack.
	 * @param bIsAutonomousOrder True when the squad's own target acquisition picked the target; the unit then
	 * keeps the cover grace it has for any weapon target instead of the stronger intent of a given order.
	 */
	void ExecuteAttackCommand(AActor* TargetActor, bool bIsAutonomousOrder);

	void ExecuteAttackGroundCommand(const FVector& TargetLocation);
	void TerminateAttackGroundCommand();

	/**
	 * @brief Terminates the current attack command and sets the active ability ID to Idle.
	 */
	void TerminateAttackCommand();

	/**
	 * @brief Initiates a patrol command for the unit between two locations.
	 * @param StartLocation The starting location of the patrol.
	 * @param PatrolToLocation The ending location of the patrol.
	 */
	void ExecutePatrol(const FVector& StartLocation, const FVector& PatrolToLocation);

	/**
	 * @brief Terminates the current patrol command and sets the active ability ID to Idle.
	 */
	void TerminatePatrol();

	/**
	 * @brief Patrols between two locations while marching: slower, with the march montage looping.
	 * @param StartLocation The starting location of the march.
	 * @param MarchToLocation The far end of the march.
	 */
	void ExecuteMarch(const FVector& StartLocation, const FVector& MarchToLocation);

	/**
	 * @brief Stops marching: restores the walk speed and the regular locomotion, active ability ID to Idle.
	 */
	void TerminateMarch();

	/**
	 * @brief Convoy hook: march walk speed in cm/s instead of MarchSpeedMultiplier × walk speed; applies at once
	 * to a running march. 0 or less restores the multiplier.
	 */
	void SetMarchSpeedOverride(const float MarchWalkSpeedCms);

	/**
	 * @brief Convoy hook: moves the far end of a running march without stopping the soldier or turning him back.
	 * @return False (nothing changes) when the soldier is not marching.
	 */
	bool RedirectMarch(const FVector& NewMarchToLocation);

	void ExecuteSwitchWeapon();
	void TerminateSwitchWeapon();

	/**
	 * @brief Rotates the unit towards a specified rotation.
	 * @param RotateToRotator The target rotation.
	 */
	void ExecuteRotateTowards(const FRotator& RotateToRotator);

	/** The animation instance for this squad unit. */
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<USquadUnitAnimInstance> AnimBp_SquadUnit;

	/**
	 * @brief Sets up the infantry weapon for this squad unit.
	 * @param NewWeapon The new weapon to assign to the unit.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupWeapon(AInfantryWeaponMaster* NewWeapon);

        void TerminatePickupWeapon();

        /**
         * @brief Exchanges the primary weapon child actor with another squad unit.
         * @param OtherUnit The unit to swap weapons with.
         * @return True when both units had valid weapons and the swap completed.
         */
        bool SwapWeaponsWithUnit(ASquadUnit* OtherUnit);

	/**
	 * @brief Sets the infantry weapon to automatically engage targets in range.
	 * @param bUseLastTarget Whether to use the last targeted actor in the first auto-engage loop.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetWeaponToAutoEngageTargets(const bool bUseLastTarget);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FName SecondaryWeaponSocketName;

	// Walk speed and acceleration while marching, as a fraction of the normal values.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "March", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float MarchSpeedMultiplier = 0.6f;

	/**
	 * @brief This unit was chosen by the sq controller to pick up the provided weapon,
	 *  will now switch weapon and disable the currently held weapon.
	 * @param TargetWeaponItem The new weapon to pick up.
	 * @post The item is destroyed and the unit will have started the switch weapon animation.
	 */
	void StartPickupWeapon(AWeaponPickup* TargetWeaponItem);

	/** Checks if the unit has a scavenger component */
	bool GetHasValidScavengerComp() const;
	bool GetHasValidRepairComp() const;

	/** Terminates scavenging */
	void TerminateScavenging();

	/**
	 * @brief Handles the death of the unit and cleans up references and components.
	 */
	virtual void UnitDies(const ERTSDeathType DeathType) override;

	// Component that contains the secondary weapon for this unit.
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Reference")
	TObjectPtr<USecondaryWeapon> M_SecondaryWeapon;

	void OnScavengeStart(UStaticMesh* ScavengeEquipment, FName ScavengeSocketName, float TotalScavengeTime,
	                     const TObjectPtr<AScavengeableObject>
	                     & ScaveObj, const TObjectPtr<UNiagaraSystem>& Effect, FName EffectSocket);

private:
	/** The current active command of the unit. */
	EAbilityID M_ActiveCommand;

	// Cover remains subordinate to the active command so tactical positioning cannot complete or replace it.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Cover", meta = (AllowPrivateAccess = "true"))
	FSquadUnitCoverRuntimeState M_CoverRuntimeState;

	// Preserves whether range-closing movement belongs to Attack or AttackGround.
	EAbilityID M_CombatAbilityBeforeRangeClosing = EAbilityID::IdNoAbility;
	// The ground of the last attack ground order; handed to his weapon or to the emplacement he crews.
	FVector M_AttackGroundLocation = FVector::ZeroVector;
	/**
	 * @brief The crew of a trench position fires an attack ground order with its gun when that reaches; otherwise he
	 * lets the gun go, so his own weapon takes the order and the squad walks him closer only if it must.
	 * @return True when the emplacement's gun took the order.
	 */
	bool TryGiveAttackGroundToEmplacement(const FVector& TargetLocation);
	/** @return The trench position he crews; null when he crews none. */
	class ARTSTrenchModification* GetOperatedTrenchPosition() const;
	FAIRequestID M_RangeClosingRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID M_CoverMoveRequestID = FAIRequestID::InvalidRequest;
	// The move out of a vehicle's path; it belongs to no command, so its completion reports to nobody.
	FAIRequestID M_VehicleDodgeRequestID = FAIRequestID::InvalidRequest;
	// The move that makes room for an allied vehicle; like the dodge it belongs to no command of the squad.
	FAIRequestID M_EvasionRequestID = FAIRequestID::InvalidRequest;

	// Every object the unit's weapon fires through while it holds its cover; given back when it leaves.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_CoverIgnoredObstacleActors;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_CoverValidatedTarget;

	FVector M_CoverValidatedTargetLocation = FVector::ZeroVector;

	UPROPERTY()
	FSquadUnitCoverCapsuleSlide M_CoverCapsuleSlide;

	// Set by the squad when a player-planned move starts; replaced or cleared by the next commanded movement.
	FSquadUnitPlannedPosition M_PlayerPlannedPosition;

	UPROPERTY()
	FSquadUnitPlannedMoveWatch M_PlannedMoveWatch;

	FTimerHandle M_PlannedMoveStartRetryTimer;

	bool bM_IsInParachuteDrop = false;

	// The request the unit currently walks its planned move with. Re-sending a planned move aborts the previous
	// request, and that abort arrives after the new one started; it must not end the squad's command.
	FAIRequestID M_PlannedMoveRequestID;

	UPROPERTY()
	FSquadUnitCoverMoveGuard M_CoverMoveGuard;

	// The emplacement this soldier crews from his cover socket and what it asks of him; set by the emplacement.
	FSquadUnitEmplacementOperation M_EmplacementOperation;

	UPROPERTY()
	FSquadUnitCoverApproachMoveState M_CoverApproachMove;

	UPROPERTY()
	FSquadUnitStressState M_Stress;

	// Fills the stress meter with health the soldier just lost and sets his stress off when it is full.
	void RecordHealthLossForStress(float HealthLost);
	bool GetIsHoldingCoverPoint() const;

	// Trench and other cargo-socket cover is the best there is: a soldier holding it never trades it for another
	// point or gives it up for a target he cannot hit from it. Only movement from an order takes him out of it.
	bool GetIsHoldingTrenchCover() const;
	void StartStress();
	void PlayStressedVoiceLine() const;
	void TickStress();
	void EndStress();

	// Keeps the spray animation and the weapon in step with what the stressed soldier is doing right now.
	void UpdateStressSpray();
	ESquadCoverSprayStance GetStressSprayStance() const;

	// Halfway through his stress the soldier leaves for cover further from his enemy, when there is any.
	void StartStressRelocation();

	/**
	 * @brief Looks for cover further from the stressed soldier's enemy that he can still reach and use.
	 * @param CoverSubsystem Cover of the soldier's world.
	 * @param OutFartherPoint The point, reserved for him, when there is one.
	 * @return False when he may not leave his point or no such cover is free.
	 */
	bool TryReserveStressRelocationPoint(URTSCoverFinderWorldSubsystem& CoverSubsystem, FRTSCoverPoint& OutFartherPoint);
	/**
	 * @brief Where the stressed soldier's enemy is, to run away from.
	 * @param OutThreatLocation His weapon's target, or else a spot out where his cover faces.
	 * @return True when it is a real target, false when it is that estimate.
	 */
	bool GetStressThreatLocation(FVector& OutThreatLocation) const;
	void ApplyStressSpeed();
	void RemoveStressSpeed();

	// Sources keeping this soldier suppressed (BeginSuppression); a destroyed source no longer counts.
	UPROPERTY()
	TArray<TWeakObjectPtr<UObject>> M_SuppressionSources;

	// Halts the soldier where he is, also mid-stride, so his animation can lie him down this frame.
	void StopSuppressedSoldierInPlace();

	// @return True once he lies in the prone pose, or when he stays in his trench or at his team weapon instead.
	bool TryLieDownForSuppression();
	void StandUpFromSuppression(bool bStandUpInPlace);

	/** The squad controller managing this unit. */
	UPROPERTY()
	TObjectPtr<ASquadController> M_SquadController;

	FTimerHandle M_TimerHandleWeaponSwitch;

	FTimerHandle M_DeathTimerHandle;

	UPROPERTY()
	int32 OwningPlayer;

	void SetOwningPlayerAndStartFow(const int32 NewOwningPlayer, const float NewVisionRange);

	// Resizes the vision bubble of the existing fow component (veterancy vision bonus); no-op before fow started.
	void SetFowVisionRadius(const float NewVisionRange) const;

	// A soldier handed to another player at runtime: its capsule and weapon must fight for the new player.
	void BeginPlay_BindToOwningPlayerChanges();
	void OnOwningPlayerChanged(uint8 OldOwningPlayer, uint8 NewOwningPlayer);

	// Red ground ring under soldiers hostile to the human player; called at BeginPlay and on every owner change
	// because squads hand their owner to soldiers after the soldiers' BeginPlay.
	void UpdateHostileMarker() const;

	/** The AI controller for this squad unit. */
	UPROPERTY()
	TObjectPtr<AAISquadUnit> M_AISquadUnit;

	/** The path the unit is following. */
	FNavPathSharedPtr M_CurrentPath;

	/** @return True when the mesh-owned squad animation instance is available. */
	bool GetIsValidAnimBpSquadUnit() const;
	bool GetIsValidOptimizationComp() const;

	/** 
	 * @return True if the AI controller is valid; otherwise, false.
	 */
	bool GetIsValidAISquadUnit();

	bool GetIsValidSecondaryWeapon();

	/**
	 * @return Whether the child actor component is valid, if not attempts to retrieve it.
	 */
	bool GetIsValidChildWeaponActor();

	/** 
	 * @brief Notifies the squad controller of the completion of the current command.
	 */
	void OnCommandComplete();

	/**
	 * @brief Callback function for when the unit's movement to a location is complete.
	 * @param RequestID The ID of the movement request that was completed.
	 * @param Result The result of the path following request.
	 * @note If the active command is a patrol command, the unit will swap between patrol points.
	 * Otherwise, the unit will call OnCommandComplete.
	 */
	UFUNCTION()
	void OnMoveCompleted(FAIRequestID RequestID, EPathFollowingResult::Type Result);

	void OnMoveCompleted_Patrol();
	void OnMoveCompleted_Scavenge();
	void OnMoveCompleted_Repair() const;
	void OnMoveCompleted_Heal(EPathFollowingResult::Type Result) const;
	void OnMoveCompleted_Capture() const;
	void OnMoveCompleted_MoveCloserToTarget();
	void OnMoveCompleted_Cover(EPathFollowingResult::Type Result);

        void DetermineDeathVoiceLine();

        void SetupSwappedWeapon(AInfantryWeaponMaster* NewWeapon);

	/** The infantry weapon assigned to this squad unit. */
	UPROPERTY()
	TObjectPtr<AInfantryWeaponMaster> M_InfantryWeapon;

	/** The current patrol state of the unit; a march uses it too. */
	FSquadUnitPatrol M_PatrolState;

	// What the march made of the movement; undone only while it is still exactly this, so a movement
	// behaviour that changed the speed in the meantime is left alone.
	float M_MarchedMaxWalkSpeed = 0.0f;
	float M_MarchedMaxAcceleration = 0.0f;
	float M_AppliedMarchSpeedMultiplier = 1.0f;
	// Convoy hook: absolute march walk speed (cm/s); 0 uses MarchSpeedMultiplier.
	float M_MarchSpeedOverrideCms = 0.0f;
	// Set while RedirectMarch replaces the move: the aborted old move must not turn the march back.
	bool bM_IsRedirectingMarch = false;

	void ApplyMarchSpeed();
	void RemoveMarchSpeed();

	// Product of the factors that effects put on the speed with ScaleMovementSpeed and did not take out yet (the
	// march and the stress included); a new base speed keeps them.
	float M_ActiveWalkSpeedScale = 1.0f;
	float M_ActiveAccelerationScale = 1.0f;

	// Set while SetWalkSpeedOverride holds the walk speed at a fixed value.
	bool bM_HasWalkSpeedOverride = false;
	// The walk speed without effects, kept up to date while the fixed walk speed hides it.
	float M_BaseWalkSpeedUnderOverride = 0.0f;

	// Multiplies the speed and what the march and the stress remember of it, so they still recognise their own.
	void MultiplyMovementSpeed(float WalkSpeedFactor, float AccelerationFactor);
	/**
	 * @brief Takes the factor of the march or the stress out again; the speed itself only changes while it is
	 * still the one that effect left behind.
	 * @param AppliedFactor The factor the effect put on the walk speed and the acceleration.
	 * @param TrackedMaxWalkSpeed The walk speed the effect left behind.
	 * @param TrackedMaxAcceleration The acceleration the effect left behind.
	 */
	void RemoveTrackedSpeedFactor(float AppliedFactor, float TrackedMaxWalkSpeed, float TrackedMaxAcceleration);

	/** The target actor for the unit to engage. */
	UPROPERTY()
	AActor* M_TargetActor;

	// Set when the attack on M_TargetActor came from the squad's aggressive stance instead of an order; such an
	// attack does not count as an attack order for cover decisions.
	bool bM_IsAttackOrderAutonomous = false;

	// Reference to the child actor comp that holds the weapon that is active.
	UPROPERTY()
	UChildActorComponent* M_ChildWeaponComp;

	UPROPERTY()
	URTSSquadUnitOptimizer* M_OptimizationComp;

	// Callback to when secondary weapon from pickup is loaded.
	void OnSecondaryWeaponLoaded(const EWeaponName NewWeaponName, TSoftClassPtr<AInfantryWeaponMaster> NewWeaponClass);

	// Precondition check: Ensure that required components are valid.
	bool OnSecondaryWeapon_ValidatePreconditions();

	// If the current primary weapon is valid, record its class and weapon name,
	// disable its search, and setup the secondary weapon mesh accordingly.
	void OnSecondaryWeapon_TransferPrimaryWeaponDetailsToSecondary(
		TSoftClassPtr<AInfantryWeaponMaster>& OutOldPrimaryWeaponClass,
		EWeaponName& OutOldPrimaryWeaponName);

	// Destroys the current child actor (if any) and resets the child actor class.
	void OnSecondaryWeapon_DestroyOldWeaponActor() const;

	// Sets the new weapon class on the child actor component, spawns the new actor,
	// and if valid, initializes it by setting the owner, owning player, updating the animation,
	// and scheduling the switch weapon completion.
	void OnSecondaryWeapon_SpawnAndInitializeNewWeapon(TSoftClassPtr<AInfantryWeaponMaster> NewWeaponClass);

	/** @brief Sets the M_ScasvengeEquipmentMesh component with provided mesh and attaches it to the parent mesh
	 * at the provided socket name. If that is successful we also create the Effect on that component. */
	void OnScavengeStart_SetupScavengeEquipmentMesh(UStaticMesh* ScavengeEquipment, const FName& ScavengeSocketName,
	                                                const TObjectPtr<UNiagaraSystem>& Effect,
	                                                const FName& EffectSocketName);

	// Checks what the current active ability is, if this is an attack ability then the unit will engage the target.
	// Else sets the weapon to auto engage targets.
	void OnSwitchWeaponCompleted();

	/**
	 * @brief Checks if there is not a weapon switch already active, if there is
	 * we return false.
	 * @return Whether the weapon switch is allowed.
	 */
	bool GetIsWeaponSwitchAllowedToStart();

	// If the unit is already switching weapons then do not allow a new switch command as it uses
	// asynchronous loading.
	bool bM_IsSwitchingWeapon;

	/** The scavenger component of this unit,
	 * is set at post init components automatically if implemented on the derived blueprint.*/
	UPROPERTY()
	TObjectPtr<UScavengerComponent> M_ScavengerComponent;

	// The repair component of this unit, is set at post init components automatically
	// if implemented on the derived blueprint.
	UPROPERTY()
	TObjectPtr<URepairComponent> M_RepairComponent;

	// The medic component of this unit, is set at post init components automatically
	// if the unit has one, as ASquadUnit_Medic does.
	UPROPERTY()
	TObjectPtr<UMedicComponent> M_MedicComponent;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_ScavengeEquipmentMesh;

	void AttachEffectAtEquipmentMesh(UNiagaraSystem* Effect, FName EffectSocket);

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> M_ScavengeEquipmentEffect;

	FTimerHandle M_SpawnSelectionTimerHandle;

	void ReportPathFollowingResultError(const EPathFollowingResult::Type Result) const;

	/** @brief Uses ErrorReporting if no child weapon actor is found. */
	void BeginPlay_SetupChildActorWeaponComp();
	// Disable affection of nav mesh on selection area, decal and healthbar.
	void BeginPlay_SetupSelectionHealthCompCollision() const;

	void BeginPlay_SetPhysicalMaterials() const;
	void BeginPlay_BindSelectionFunctions();

	/**
	 * @brief Makes the dying unit unselectable and takes its command off it without reporting it yet.
	 * @param OutIsSelected Whether the unit was selected.
	 * @param OutUnfinishedCommand The command it had not finished; reported once it left its squad.
	 */
	void UnitDies_HandleSelectionAndCommand(bool& OutIsSelected, EAbilityID& OutUnfinishedCommand);

	/**
	 * @brief Removes the unit from the squad controller, then lets the squad check whether its remaining units
	 * finished the command the dead unit was still on. Reporting it while the unit was still a squad member
	 * counted the body as arrived and ran the squad's command follow-up (retreat cleanup, the next queued order)
	 * in the middle of the death.
	 */
	void UnitDies_RemoveFromSquadController(bool bIsSelected, ERTSDeathType DeathType, EAbilityID UnfinishedCommand);

	/** @brief Notifies the animation instance that the unit is dying. */
	void UnitDies_NotifyAnimInstance();

	/** @return Whether the animation Blueprint should select a crouched death montage for this death. */
	bool UnitDies_GetShouldUseCrouchedDeathMontage() const;

	/** Starts the selected montage and schedules the death transition shortly before its natural end. */
	void UnitDies_StartDeathSequence(bool bUseCrouchedDeathMontage);

	/** Continues into ragdoll or immediate destruction exactly once after the montage phase. */
	void UnitDies_OnDeathMontageFinished();

	/** @param MontageDuration Actual one-pass duration used to transition at 95 percent playback. */
	void UnitDies_ScheduleDeathMontageTransition(float MontageDuration);

	/** @brief Destroys the infantry weapon if it is valid. */
	void UnitDies_DestroyInfantryWeapon();

	/** @brief Removes the unit from the AI controller. */
	void UnitDies_RemoveFromAIController();

	/** @brief Clears timers, hides the health bar, disables collision, and deregisters from the game state. */
	void UnitDies_CleanupComponents();

	/** @brief Schedules the destruction of the unit after a delay. */
	void UnitDies_ScheduleDestruction();

	/** @brief Stops everything that still moves or tends the living soldier, so physics owns the body alone. */
	void UnitDies_ReleaseBodyForRagdoll();

	/** @return Whether one more ragdoll fits the cap shared with thrown crew; if not the soldier keeps his montage. */
	bool UnitDies_GetFitsRagdollBudget() const;

	/** @brief Keeps the shared ragdoll count honest; safe to call again with the same value. */
	void UnitDies_SetCountsAsSimulatingRagdoll(bool bCounts);

	/** @brief Schedules the end of the simulation, after which the corpse sinks away. */
	void UnitDies_ScheduleCorpseSink();

	/**
	 * @brief Freezes the corpse and leaves a battlefield corpse in its place, or starts lowering it when corpses are
	 * off or this mesh has none; a body that just vanishes pops on screen.
	 */
	void UnitDies_StartCorpseSink();

	/** @return Whether a battlefield corpse took this soldier's place; it lies like the body lies now. */
	bool UnitDies_TryLeaveCorpse() const;

	void UnitDies_TickCorpseSink();

	/**
	 * @brief Remembers how this hit would throw the body. It must run before the damage: the same call can kill.
	 * @param DamageAmount Damage of this hit, sets how far the body flies.
	 * @param DamageEvent Blast events carry their epicentre; the others are hits along the causer's heading.
	 * @param DamageCauser The projectile; nullptr for instant-hit weapons.
	 */
	void RecordDeathHit(float DamageAmount, FDamageEvent const& DamageEvent, const AActor* DamageCauser);

	bool bM_HasCompletedDeathMontage = false;

	FSquadUnitDeathHit M_DeathHit;

	bool bM_CountsAsSimulatingRagdoll = false;

	float M_CorpseSinkSecondsLeft = 0.f;

	void StopMovementAndClearPath();
	void UpdateAutomaticCover(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void LeaveCoverUnusableAgainstTarget(const TCHAR* Reason);
	bool GetIsSquadEligibleForAutomaticCover() const;
	bool GetIsCoverSearchOnCooldown() const;
	bool GetHasCoverStepTimedOut() const;
	void StartCoverStepDeadline(float DurationSeconds);
	void DelayNextCoverSearch(float DelaySeconds);
	bool GetIsCoverAnimationOutOfSync() const;
	void TryStartAutomaticCover(URTSCoverFinderWorldSubsystem& CoverSubsystem);

	/**
	 * @brief Reserves a cover point, by the enemy's position when there is one, and sets the unit walking to it.
	 * @param CoverSubsystem Cover service that scores and reserves the points.
	 * @param TargetActor Enemy the point must shield from and allow firing at; nullptr takes the nearest point.
	 * @param TargetLocation Where that enemy is; unused without one.
	 * @return True when the unit now has a point and is on its way to it.
	 */
	bool TryReserveAndWalkToCover(
		URTSCoverFinderWorldSubsystem& CoverSubsystem,
		AActor* TargetActor,
		const FVector& TargetLocation);

	bool StartCoverMovement();
	float GetCoverWalkDeadlineSeconds() const;
	void FinishCoverMovement();
	void StopCoverMovementWithoutCallback();

	/**
	 * @brief Ends an overdue walk to a near cover point on the point itself when nobody sees the soldier: off screen
	 * the optimizer moves him in steps longer than the arrival radius, so he would step over the point back and forth.
	 * @return False when the walk still has to be restarted or given up.
	 */
	bool TryArriveAtCoverPointUnseen();

	// Rolls the designer's chance for this assignment and, when it comes up, starts watching the run.
	void PlanCoverApproachMove();

	// Runs many times a second during the walk: starts the move at the one distance it fits, then keeps its
	// travel on target while it plays.
	void TickCoverApproachWatch();

	// Rescales the rest of the playing move so that it ends on the cover point, whatever slopes did to it.
	void CorrectCoverApproachMoveTravel();

	/**
	 * @brief Checks that the straight run from here onto the cover point is free and the unit is on it already.
	 * @param ApproachDirection Horizontal direction from the unit to its cover point.
	 * @return True when a root-motion move along that line ends on the point without hitting anything.
	 */
	bool GetCanApproachCoverInStraightLine(const FVector& ApproachDirection) const;

	/**
	 * @brief Stops the walk and plays the move, turned and scaled so its travel ends on the cover point.
	 * @param Travel Measured travel of the chosen move.
	 * @param DistanceToCoverPoint Horizontal distance still to cover.
	 * @param ApproachDirection Horizontal direction from the unit to its cover point.
	 */
	void StartCoverApproachMove(
		const struct FSquadUnitCoverApproachTravel& Travel,
		float DistanceToCoverPoint,
		const FVector& ApproachDirection);

	// Enters cover where the move ended, or walks the rest when it was cut short.
	void FinishCoverApproachMove();
	void StopCoverApproachMove();
	void AbandonUnreachableCoverPoint();
	void EnterAssignedCover();
	void UpdateMovingToCover(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void UpdateEnteringCover();
	void UpdateProtectedCover(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void UpdateExposedCover(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	// The cover updates of a soldier who crews an emplacement: its gun decides when he stands, not his own target.
	void UpdateProtectedCoverAtEmplacement();
	void UpdateExposedCoverAtEmplacement();

	/**
	 * @brief Moves a unit in cover to a clearly better point once the enemy is no longer behind its cover.
	 * Only one unit of a squad walks at a time, so the squad keeps firing while it shifts.
	 * @param CoverSubsystem Cover service that scores and reserves the points.
	 * @param TargetActor The enemy this unit is shooting at.
	 * @param TargetLocation That enemy's aim location.
	 * @return True when the unit gave up its point for a new one.
	 */
	bool TryRepositionToBetterCombatCover(
		URTSCoverFinderWorldSubsystem& CoverSubsystem,
		AActor& TargetActor,
		const FVector& TargetLocation);

	/**
	 * @brief Collects the enemies this unit wants cover from: its own target and those of its squad mates.
	 * @param TargetActor The enemy this unit is shooting at.
	 * @param TargetLocation That enemy's aim location.
	 * @return The threats, with this unit's target first.
	 */
	FRTSCombatCoverThreats BuildCombatCoverThreats(const AActor& TargetActor, const FVector& TargetLocation) const;

	// Cover must stay clearly inside weapon range, or entering it would make the squad walk closer again.
	float GetMaximumCoverDistanceToTarget() const;

	// Combat cover is kept at the distances this range fights at; zero when the unit has no weapon.
	float GetCombatCoverWeaponRange() const;
	bool GetIsSquadMateWalkingToCover() const;
	void ReturnToProtectedCover(const TCHAR* Reason);

	/**
	 * @brief Decides whether a point that dropped out of the latest cover scan is really gone.
	 * @return True when the cover object no longer exists or the point stayed missing past the tolerance.
	 */
	bool GetHasLostCoverPoint(const URTSCoverFinderWorldSubsystem& CoverSubsystem);

	// Debug only: what about the unit or its squad no longer allows automatic cover.
	void LogCoverKeepDenied() const;

	/**
	 * @brief Keeps a stepped-out unit in its firing position, without firing, through a short spell in which its
	 * weapon has no target or one this point cannot reach. Weapons swap targets often; stepping back at once
	 * made units step back and out again every second.
	 * @param StepBackReason Logged when the spell outlasts the hold time and the unit steps back after all.
	 */
	void HoldExposedCoverWithoutUsableTarget(const TCHAR* StepBackReason);
	void ExposeFromStandingCover();
	void RequestCoverEnterAnimation();

	// Bound to the animation instance so capsule and cover state follow a transition on the frame it completes.
	void OnCoverAnimActionChanged(ESquadCoverAnimAction NewAction);
	void OnCoverAnimReachedProtected();
	void OnCoverAnimReachedExposed();

	// Polled backstop for the callback above; also ends transitions whose montage never advanced.
	void SyncCoverStateWithAnimation();
	void StartCoverTransitionDeadline();
	void LogCoverAlignmentResidual(const TCHAR* ReachedPose, const FVector& ExpectedLocation) const;

	/** @return Where the unit stops before its enter clip: the cover point plus the clip's designer offset. */
	FVector GetCoverEntryLocation() const;
	FVector GetCoverEntryLocationForPoint(const FRTSCoverPoint& CoverPoint) const;

	/** @return Whether no stairs lie between his feet and this place; always so outside climbable ruins. */
	bool GetIsOnFloorOf(const FVector& Place) const;
	/** @return As GetIsOnFloorOf, but going by height alone: the last steps of a stairs count as the floor they lead to. */
	bool GetIsAtHeightOf(const FVector& Place) const;
	/** @return Whether he is beside this place but cannot step over: the last steps of a stairs lie beside the floor they lead to. */
	bool GetIsBehindRailing(const FVector& Place) const;
	/** @return False on a floor of a climbable ruin that ends between the point and the start of the enter clip. */
	bool GetHasRoomForCoverEnterClip(const FRTSCoverPoint& CoverPoint, const FVector& ClipStart) const;

	/** @return Where the enter clip starts: the entry location, moved along when the point is held on a socket. */
	FVector GetCoverEnterClipStartLocation() const;

	// For a point that is held on its socket: switches the unit's movement off so it can be placed there.
	void SnapToCoverSocketIfWanted();

	// Puts a unit that held its point on a socket back on the point's navmesh location, able to walk again.
	void ReturnFromCoverSocket();

	// Tells the actor that owns the socket of the assigned point that this unit took it or gave it up.
	void NotifyCoverSocketSource(const bool bIsOnSocket);

	/**
	 * @brief Uses the player's planned position before the automatic search runs.
	 * @param CoverSubsystem Subsystem that owns the reservation of a planned cover point.
	 * @return True when the plan decided what the unit does, so no automatic search must follow.
	 */
	bool TryUsePlayerPlannedPosition(URTSCoverFinderWorldSubsystem& CoverSubsystem);

	/**
	 * @brief Gives a unit that is walking to a planned cover position that point right away, so the order's walk
	 * is its approach and it need not wait for its squad before taking cover.
	 * @param CoverSubsystem Subsystem that owns the reservation of the planned point.
	 * @return True when the point is now assigned to this unit.
	 */
	bool TryAssignPlannedCoverForWalk(URTSCoverFinderWorldSubsystem& CoverSubsystem);

	// Called when the order's walk is over: takes the cover it led to, or walks whatever is left.
	void EnterPlannedCoverAfterWalk();

	// Ends a cover walk that the stopped movement command was carrying; cover the unit already holds stays.
	void CancelCoverWalkForTerminatedMovement();
	void ApplyPlayerPlannedFacing();

	/**
	 * @brief Starts walking to a player-planned position as this unit's part of its squad's move command.
	 * @param PlannedPosition Where the squads-only move preview put this soldier.
	 */
	void ExecutePlannedMove(const FSquadUnitPlannedPosition& PlannedPosition);

	ESquadPlannedMoveStart StartPlannedMoveRequest(const FVector& ArrivalLocation);

	void ClearPlayerPlannedPosition();

	// Off screen the optimizer moves a soldier in steps longer than the arrival radius, so it steps over its slot
	// back and forth; nobody can see it being put on the slot instead.
	void PlaceUnseenUnitOnPlannedPosition(const FVector& ArrivalLocation);

	// A soldier ordered away in the middle of a root-motion cover clip cannot start walking until it ended.
	void RetryPlannedMoveStart();

	/**
	 * @brief Paths from the closest navigable spot when the unit itself stands off the navmesh.
	 * A soldier pressed against its cover can stand inside the margin the navmesh keeps around the obstacle.
	 * @param MoveRequest The request that could not be started from where the unit stands.
	 * @return True when the unit is now walking.
	 */
	bool StartPlannedMoveFromNearestNavigableLocation(const FAIMoveRequest& MoveRequest);

	// Called with the tactical cover update; finishes a walk whose unit circles its destination.
	void UpdatePlannedMoveArrival();

	/**
	 * @brief Ends an overdue walk along a path without planned position: orders by the enemy AI and missions, and
	 * player orders to a mixed selection. Without it the squad waits forever for a soldier who never arrives.
	 */
	void UpdateUnplannedWalkArrival();

	/**
	 * @brief Times how long the unit has been walking close to its goal.
	 * @return True once, when a unit that walks straight in would long have arrived; the timing then starts over.
	 */
	bool GetIsWalkOverdueNearGoal(bool bIsWalking, const FVector& ArrivalLocation);
	void CompletePlannedMoveInPlace();
	FVector GetCoverExposedLocation() const;
	FVector GetCoverLocalOffsetInWorld(
		const FRTSCoverPoint& CoverPoint,
		const FSquadUnitCoverLocalOffset& LocalOffset) const;

	/**
	 * @brief Puts the capsule on a cover location, sliding when it is visibly off and a duration is given.
	 * @param TargetLocation Cover point, entry location, or exposed location; height is ignored, unless the
	 * unit is snapped to a cover socket: then it is where the unit's feet go.
	 * @param SlideSeconds Zero places the capsule immediately.
	 */
	void AlignCapsuleToCoverLocation(const FVector& TargetLocation, float SlideSeconds);
	void PlaceCapsuleAtCoverLocation(const FVector& TargetLocation);
	void TickCoverCapsuleSlide();
	void FinishCoverCapsuleSlide();
	void StopCoverCapsuleSlide();
	void ClearCoverStateInternal(bool bStopCoverMovement);

	// Leaves cover and records why, so repeated enter and leave cycles can be traced in the log.
	void LeaveCoverForReason(const TCHAR* Reason);
	void CancelAutomaticCoverForCommandMovement(const TCHAR* MovementSource);
	void SetCoverWeaponFireBlocked(bool bBlocked) const;
	/**
	 * @brief Lets the unit's weapon fire through its own cover for as long as it holds the point.
	 * Covers everything in front of the unit there except what belongs to an enemy, which it must still be
	 * able to shoot at.
	 * @param CoverSubsystem Cover service that knows which objects make up the cover at the assigned point.
	 */
	void IgnoreCoverObstaclesWithWeapon(const URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void StopIgnoringCoverObstaclesWithWeapon();
	void ApplyCurrentCoverWeaponState();
	bool GetIsCoverObstacleOwnedByEnemy(const AActor& ObstacleActor) const;
	AActor* GetCurrentCoverTarget(FVector& OutTargetLocation) const;

	/**
	 * @brief Picks the enemy the unit's cover is judged against.
	 * Normally the weapon's target. Under an attack order it is the ordered enemy whenever that enemy is in
	 * weapon range, also when the weapon is on someone else: the order has priority over staying in cover.
	 * An attack the squad's aggressive stance started is not an order and is judged like any weapon target.
	 * @param OutTargetLocation Where that enemy is.
	 * @param bOutIsAttackOrderTarget True when the result is the enemy named by an attack order.
	 * @return The enemy, or nullptr when there is nobody to judge the cover against.
	 */
	AActor* GetCoverJudgementTarget(FVector& OutTargetLocation, bool& bOutIsAttackOrderTarget) const;

	/**
	 * @brief Tests the occupied point against the target and decides what an unusable point means right now.
	 * @param CoverSubsystem Cover service that owns the firing-lane test.
	 * @param TargetActor Enemy from GetCoverJudgementTarget.
	 * @param TargetLocation Where that enemy is.
	 * @param bTargetIsAttackOrder True when the squad was ordered to attack this enemy.
	 * @param OutShouldLeaveCover True when the point is unusable and the unit must give it up now.
	 * @return True when the point is usable against the target; false while the unit waits or must leave.
	 */
	bool GetIsCoverUsableAgainstTarget(
		URTSCoverFinderWorldSubsystem& CoverSubsystem,
		AActor& TargetActor,
		const FVector& TargetLocation,
		bool bTargetIsAttackOrder,
		bool& OutShouldLeaveCover);
	ESquadIdleAnimationPose GetAssignedCoverAnimationPose() const;
	bool GetShouldRevalidateCoverLane(const AActor& TargetActor, const FVector& TargetLocation) const;
	void RecordValidatedCoverTarget(AActor* TargetActor, const FVector& TargetLocation);
	void PrepareForRangeClosingMovement(EAbilityID MovementAbility);
	void RestoreCombatAbilityAfterRangeClosing();

	void Debug_Weapons(const FString& DebugMessage, const FColor Color);

	void OnDataLoaded_InitExperienceWorth();
	// Set after the squad controller is set so value can be aligned with squad data value.
	float M_ExperienceWorth;

	void OnMoveToSelfPathFindingFailed(
		const EPathFollowingRequestResult::Type RequestResult,
		const FVector& MoveToLocation, const EAbilityID MoveContext);

	/**
	 * @brief A walk that never started (already at the goal, or a retreat whose move request failed) still has to
	 * reach the squad, or the squad waits for this unit until it dies; a retreating one also stays unselectable.
	 * Reported on the next tick: the squad is still handing out the walks to its units right now.
	 * @param MoveContext The order that the walk was for.
	 */
	void ReportUnstartedMoveNextTick(EAbilityID MoveContext);

	/**
	 * @brief For a move order that found no path from where he stands: he tries again, is put beside his squad once, and
	 * reports the order as done when that fails too. Happens to a soldier who still drops to the ground after spawning, or
	 * who stands off the navmesh. See Docs/Units/Squads/SquadUnstartedMove.md.
	 */
	void RetryUnstartedMoveSoon(const FVector& MoveToLocation);
	void RetryUnstartedMove();
	bool GetStillWaitsForPath();
	/** @return False while something else decides where he is: a fall, a parachute, a vehicle, a gun. */
	bool GetMayBePlacedNearMates();
	/** @return Whether he was placed and walks. He stays where he is when no path leads on from any place either. */
	bool TryStartMoveNearMates(const FAIMoveRequest& MoveRequest);
	bool TryStartPlannedMoveNearMates();
	/** @brief For either kind of move order, the squad's or the one with a place of his own. */
	bool TryStartActiveMoveNearMates();
	/**
	 * @brief Two ends of a walk are no arrival. The squad's path is shared, so a soldier off the navmesh may start on it and then
	 * stand against a wall. And a path becomes invalid when the navmesh is rebuilt and no new one is found from where he stands.
	 * @return Whether he walks again or will try to, so that this end of his walk is not reported to the squad.
	 */
	bool TryWalkOnAfterBrokenWalk(EPathFollowingResult::Type Result);
	bool TryWalkOnAfterLostPath();
	/** @brief The stairs of a climbable ruin are one man wide: who is held up there, or ends below his floor, walks on in a second. */
	bool TryWalkOnToOrderedFloor(EPathFollowingResult::Type Result);

	/**
	 * @brief Unseen soldiers move in half-second steps. One who steps past the foot of a stairs pushes against it from below, or
	 * stands right under his next path point: he neither arrives nor counts as blocked. He gets a new path from there.
	 * @return Whether he was sent off again.
	 */
	bool TryLeaveSpotUnderPath();

	/**
	 * @brief Puts a soldier who hangs on an edge a metre further along his path.
	 * @param Goal Where he has to go.
	 */
	void StepAlongPath(const FVector& Goal);
	void StartUnstartedMoveTimer();
	/** @brief Tries to start the planned move for a while; then he is put beside his squad or completes it in place. */
	void StartPlannedMoveRetries();
	bool GetStandsOnNavmesh() const;
	void PlaceNearMates(const FVector& Feet, const FString& Reason);
	FNavPathSharedPtr FindPathFrom(const FVector& Feet, const FAIMoveRequest& MoveRequest) const;
	FAIMoveRequest MakeSoldierMoveRequest(const FVector& Goal) const;

	FSquadUnstartedMove M_UnstartedMove;
	FSquadMoveReport M_MoveReport;
	FTimerHandle M_UnstartedMoveTimer;
	int32 M_TimesPlacedNearMates = 0;

	void OnMoveToActorRequestFailed(const AActor* TargetActor,
	                                const EAbilityID AbilityToMoveFor,
	                                const bool bFailedBeforeMakingRequest,
	                                EPathFollowingRequestResult::Type RequestResult);
	FAIMoveRequest CreateMoveToActorRequest(
		AActor* GoalActor, const float AcceptanceRadius,
		const bool bAllowPartialPathFinding = true);
	// Performs RTS error check.
	bool EnsureRepairComponentIsValid() const;
	void OnSquadUnitSpawned_SetEnabled(const float TimeNotSelectable, const FVector& SquadUnitLocation);
	void SetSelectableAfterSpawn() const;
	// Gives back the movement and attached-actor visibility HoldHiddenForTraining took away.
	void ReleaseMovementHeldForTraining();
	void HideAttachedActorsHeldForTraining();
	void ShowAttachedActorsHeldForTraining();
	// Set by HoldHiddenForTraining while the character movement is switched off.
	bool bM_IsMovementHeldForTraining = false;
	// Attached actors (weapons) HoldHiddenForTraining hid, so release shows exactly those again.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_AttachedActorsHiddenForTraining;
	UPROPERTY()
	float M_LastPatrolMoveTimeOut = 0.f;
	// Set when killed at the start of the game to simulate damage on the squad.
	bool bM_NoDeathVoiceLineOnDeath = false;
	// Set when a vehicle ran him over: the crush blood replaces the regular ragdoll death effects.
	bool bM_WasRunOver = false;
	// Set on a client's puppet of a host soldier, see SetIsHostDrivenPuppet. Never set in a standalone game.
	bool bM_IsHostDrivenPuppet = false;
	FRTSNetSoldierTarget M_NetCombat;
	uint16 M_NetWeaponRevision = 0;
	FRTSNetSoldierVisual M_NetVisual;
	void NetCopy_ChangeEquipment(ERTSNetInfantryActivity Old, ERTSNetInfantryActivity Next);
	bool bM_NetKnocked = false;
	bool bM_NetCarrierChanged = false;
	bool bM_NetThrowing = false;
	bool bM_NetMayScream = false;

	// Model and equipment hidden by SetIsHiddenInCargo; empty while he is in sight.
	UPROPERTY()
	TArray<TWeakObjectPtr<USceneComponent>> M_PartsHiddenInCargo;
	void NetCopy_NoteWeapon();
	UWeaponState* NetCopy_WeaponState() const;
	UPROPERTY()
	TWeakObjectPtr<UWeaponState> M_NetWeapon;
	void NetCopy_CacheWeapon();
	void UnitDies_EndActor();
	void NetCopy_NoteDeath(ERTSDeathType DeathType, bool bCrouched) const;
	void NetCopy_ApplyActivity(ERTSNetInfantryActivity Old, const FRTSNetSoldierState& State);
	void NetCopy_StartCrew(uint8 Extra);
	void NetCopy_StartMarch();
	void NetCopy_ReadActivity(FRTSNetSoldierState& State) const;
	void NetCopy_ReadTool(FRTSNetSoldierState& State) const;
	void NetCopy_SetTool(int32 Tool);
	void RunOver_PlayScream() const;
	void RunOver_SpawnBlood(const FVector& DriveDirection) const;
	bool RunOver_GetMayDodgeNow() const;
};
