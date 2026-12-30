// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"

#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerViewsSubsystem.h"
#include "RTS_Survival/Utils/Rendering/RTSRenderPerf.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"

#include <RTS_Survival/FOWSystem/FowComponent/FowType.h>

#include "AIController.h"
#include "BrainComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AISquadUnit/AISquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/GameUI/ActionUI/ItemActionUI/W_ItemActionUI.h"
#include "Engine/StreamableManager.h"
#include "Engine/AssetManager.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.h"
#include "RTS_Survival/Audio/SpacialVoiceLinePlayer/SquadUnitSpacialVoiceLinePlayer/SquadUnitSpatialVoiceLinePlayer.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/GameState/UnitDataHelpers/UnitDataHelpers.h"
#include "RTS_Survival/PickupItems/Items/WeaponPickUp/WeaponPickup.h"
#include "Components/ChildActorComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairComponent.h"
#include "RTS_Survival/RTSComponents/MedicComponent/MedicComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSSquadUnitOptimizer/RTSSquadUnitOptimizer.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "Components/CapsuleComponent.h"
#include "RTS_Survival/Units/Ragdoll/RTSCorpseSubsystem.h"
#include "RTS_Survival/Units/Ragdoll/RTSRagdollSubsystem.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderDeveloperSettings.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverSocketSource.h"
#include "RTS_Survival/Scavenging/ScavengerComponent/ScavengerComponent.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Weapons/InfantryWeapon/SecondaryWeaponComp/SecondaryWeapon.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Utils/UnitGroundRecovery/RTSUnitGroundRecovery.h"

namespace SquadUnitGroundRecovery
{
	// A soldier that keeps falling through the world after this many recoveries dies instead.
	constexpr int32 MaxFellOutOfWorldRecoveries = 3;
	constexpr float CapsuleGroundClearanceCm = 2.0f;
}

static float GetSoldierGroundRecoveryOriginHeight(const ASquadUnit& SquadUnit)
{
	const UCapsuleComponent* Capsule = SquadUnit.GetCapsuleComponent();
	const float HalfHeight = IsValid(Capsule) ? Capsule->GetScaledCapsuleHalfHeight() : 0.0f;
	return HalfHeight + SquadUnitGroundRecovery::CapsuleGroundClearanceCm;
}

DEFINE_LOG_CATEGORY_STATIC(LogRTSSquadUnitCover, Log, All);

/**
 * @brief Whether any player saw this soldier's mesh within the given time.
 * Answers for the local screen only: the renderer knows no other screen. A host must also ask the views of the
 * other players it serves before it treats a soldier as unseen.
 * @param ValidUnitMesh The soldier's mesh; the caller checks that it is valid.
 * @param ToleranceSeconds How long ago the mesh may last have been rendered.
 */
static bool GetWasSquadUnitMeshRecentlySeenByAnyPlayer(const USkeletalMeshComponent* ValidUnitMesh,
                                                       const float ToleranceSeconds)
{
	if (ValidUnitMesh->WasRecentlyRendered(ToleranceSeconds))
	{
		return true;
	}
	// Rendering only tells about this machine's screen; a player on another machine may be looking at the soldier.
	const UWorld* World = ValidUnitMesh->GetWorld();
	const URTSPlayerViewsSubsystem* PlayerViews = World ? World->GetSubsystem<URTSPlayerViewsSubsystem>() : nullptr;
	return PlayerViews && PlayerViews->GetNumRemoteViews() > 0
		&& PlayerViews->GetIsInAnyRemoteView(ValidUnitMesh->GetComponentLocation());
}

namespace SquadUnitCoverMoveStatics
{
	// Beyond this the unit did not really reach its slot and would stand in a neighbour's place or in the open.
	constexpr float MaximumOccupancyDistance = 90.0f;
	// Deadline assumes the unit averages at least this share of its top speed, plus a fixed grace period.
	constexpr float ExpectedAverageSpeedRatio = 0.5f;
	constexpr float MinimumExpectedSpeed = 60.0f;
	constexpr float ApproachGraceSeconds = 1.5f;
	// An overdue walk this close to its point may end on it when nobody has seen the unit for this long.
	constexpr float MaximumUnseenArrivalDistance = 350.0f;
	constexpr float UnseenArrivalToleranceSeconds = 0.5f;

	// Path following stops up to an agent radius off; this slide puts the unit on the clip's exact start position.
	constexpr float ArrivalSettleSeconds = 0.2f;
	// Short enough to read as weight shift, long enough to hide what a root-motion clip left over.
	constexpr float ReconcileSlideSeconds = 0.15f;
	constexpr float CapsuleSlideTickSeconds = 1.0f / 60.0f;
	constexpr float CapsuleAlignmentTolerance = 1.0f;
	constexpr float MaximumRestingCapsuleError = 5.0f;
	// The animation refuses a cover pose until locomotion settled; after this long the unit gives the point up.
	constexpr float MaximumEnterRequestSeconds = 3.0f;
	// Added to a montage's length before its transition is treated as not ticking, e.g. on an unrendered mesh.
	constexpr float TransitionDeadlineMarginSeconds = 0.75f;

	// The run is checked this often for the moment an approach move fits.
	constexpr float ApproachWatchTickSeconds = 1.0f / 60.0f;
	// The clip's travel is stretched or shortened by at most this much to end exactly on the point.
	constexpr float ApproachMinimumTravelScale = 0.85f;
	constexpr float ApproachMaximumTravelScale = 1.15f;
	// While the move plays, its travel is corrected within these wider limits for what the ground did to it.
	constexpr float ApproachMinimumCorrectionScale = 0.5f;
	constexpr float ApproachMaximumCorrectionScale = 1.6f;
	// With less of the clip's travel left than this, a correction would be a visible jerk for no gain.
	constexpr float ApproachMinimumTravelToCorrect = 10.0f;
	// A walk shorter than this many times the move's travel has no run-up worth ending with a slide.
	constexpr float ApproachMinimumRunUpRatio = 1.5f;
	// The unit must already be running at the point, not turning toward it or standing.
	constexpr float ApproachMinimumSpeed = 200.0f;
	constexpr float ApproachMinimumHeadingAlignment = 0.9f;
	// The unit may come in along its cover, but not from the enemy's side of it: the move would end with the
	// unit's back to the cover it then has to turn to.
	constexpr float ApproachMinimumCoverFacingAlignment = 0.0f;
	// Root motion follows the floor, but not up a ledge or down a drop.
	constexpr float ApproachMaximumHeightDifference = 60.0f;
	constexpr float ApproachObstacleTraceHeight = 50.0f;
	// A unit nobody sees gains nothing from the move, and its movement ticks too coarsely to carry it out.
	constexpr float ApproachRecentlyRenderedSeconds = 0.25f;
	constexpr int32 PercentScale = 100;

	ESquadIdleAnimationPose GetCoverAnimationPose(const ERTSCoverType CoverType)
	{
		switch (CoverType)
		{
		case ERTSCoverType::StandingLeft:
			return ESquadIdleAnimationPose::StandingCoverLeft;
		case ERTSCoverType::StandingRight:
			return ESquadIdleAnimationPose::StandingCoverRight;
		case ERTSCoverType::TrenchStandUp:
			return ESquadIdleAnimationPose::TrenchCover;
		case ERTSCoverType::Prone:
			return ESquadIdleAnimationPose::ProneCover;
		case ERTSCoverType::Crouch:
		default:
			return ESquadIdleAnimationPose::CrouchCover;
		}
	}
}

bool FSquadUnitCoverRuntimeState::GetHasAssignment() const
{
	return State != ESquadUnitCoverState::None;
}

bool FSquadUnitCoverRuntimeState::GetIsOccupyingCover() const
{
	return State == ESquadUnitCoverState::Protected || State == ESquadUnitCoverState::Exposed;
}

void FSquadUnitCoverRuntimeState::Reset()
{
	State = ESquadUnitCoverState::None;
	UseReason = ESquadUnitCoverUseReason::None;
	AssignedCoverPoint = FRTSCoverPoint();
}

namespace SquadUnitDeathStatics
{
	constexpr float CorpseSinkInterval = 1.f / 30.f;
}

ASquadUnit::ASquadUnit(const FObjectInitializer& ObjectInitializer):
	Super(ObjectInitializer), AnimBp_SquadUnit(nullptr), M_ActiveCommand(EAbilityID::IdIdle),
	M_SquadController(nullptr),
	M_AISquadUnit(nullptr), M_InfantryWeapon(nullptr), bM_IsSwitchingWeapon(false)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
	M_SecondaryWeapon = CreateDefaultSubobject<USecondaryWeapon>("SecondaryWeapon");
	OwningPlayer = 0;
	M_OptimizationComp = CreateDefaultSubobject<URTSSquadUnitOptimizer>("RTSSquadOptimizer");
}

bool ASquadUnit::GetIsUnitIdle() const
{
	if (not GetIsValidRTSComponent() || not GetIsValidSquadController())
	{
		return false;
	}
	const bool bIdleInCommands = M_SquadController->GetIsUnitIdle();
	return bIdleInCommands;
}

bool ASquadUnit::GetIsUnitInCombat() const
{
	if (not GetIsValidRTSComponent())
	{
		return false;
	}
	return RTSComponent->GetIsUnitInCombat();
}

bool ASquadUnit::SetCoverAssignment(
	const FRTSCoverPoint& CoverPoint,
	const ESquadUnitCoverUseReason UseReason)
{
	if (UseReason == ESquadUnitCoverUseReason::None)
	{
		RTSFunctionLibrary::ReportError(
			"ASquadUnit::SetCoverAssignment requires a cover use reason for unit: " + GetName());
		return false;
	}
	if (M_CoverRuntimeState.GetHasAssignment())
	{
		ClearCoverState();
	}
	M_CoverRuntimeState.AssignedCoverPoint = CoverPoint;
	M_CoverRuntimeState.UseReason = UseReason;
	M_CoverRuntimeState.State = ESquadUnitCoverState::Assigned;
	M_CoverMoveGuard.bHasRestartedApproach = false;
	const UWorld* World = GetWorld();
	M_CoverMoveGuard.AssignedWorldSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.0f;
	M_CoverMoveGuard.InvalidTargetSinceWorldSeconds = -1.0f;
	M_CoverMoveGuard.ExposedWithoutTargetSinceWorldSeconds = -1.0f;
	M_CoverMoveGuard.PointUnpublishedSinceWorldSeconds = -1.0f;
	M_CoverMoveGuard.EarliestExposeWorldSeconds = 0.0f;
	M_CoverApproachMove = FSquadUnitCoverApproachMoveState();
	return true;
}

bool ASquadUnit::SetCoverState(const ESquadUnitCoverState NewState)
{
	if (NewState == ESquadUnitCoverState::None)
	{
		ClearCoverState();
		return true;
	}
	if (not M_CoverRuntimeState.GetHasAssignment())
	{
		RTSFunctionLibrary::ReportError(
			"ASquadUnit::SetCoverState cannot advance an unassigned cover state for unit: " + GetName());
		return false;
	}
	M_CoverRuntimeState.State = NewState;
	return true;
}

void ASquadUnit::ClearCoverState()
{
	ClearCoverStateInternal(true);
}

void ASquadUnit::UpdateAutomaticCover(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (not IsUnitAlive())
	{
		ClearCoverStateInternal(false);
		return;
	}
	// A suppressed soldier lies where he went down; he neither looks for cover nor walks to it.
	if (GetIsSuppressed())
	{
		return;
	}
	if (not M_CoverRuntimeState.GetHasAssignment())
	{
		if (TryAssignPlannedCoverForWalk(CoverSubsystem))
		{
			return;
		}
		if (not GetIsCoverSearchOnCooldown() && GetCanUseAutomaticCover())
		{
			TryStartAutomaticCover(CoverSubsystem);
		}
		return;
	}
	if (GetHasLostCoverPoint(CoverSubsystem))
	{
		LeaveCoverForReason(TEXT("point no longer published"));
		return;
	}
	if (GetIsCoverAnimationOutOfSync())
	{
		LeaveCoverForReason(TEXT("cover pose was cleared on the animation instance"));
		return;
	}
	if (M_CoverRuntimeState.State != ESquadUnitCoverState::MovingToCover &&
		M_CoverRuntimeState.State != ESquadUnitCoverState::Assigned &&
		not GetMayKeepAutomaticCover())
	{
		LogCoverKeepDenied();
		LeaveCoverForReason(TEXT("unit may no longer use automatic cover"));
		return;
	}
	SyncCoverStateWithAnimation();
	// A stressed soldier that holds a point neither steps out nor trades it for a better one: his stress
	// decides what he does there.
	if (GetIsStressed() && GetIsHoldingCoverPoint())
	{
		return;
	}
	switch (M_CoverRuntimeState.State)
	{
	case ESquadUnitCoverState::EnteringCover:
		UpdateEnteringCover();
		break;
	case ESquadUnitCoverState::Protected:
		UpdateProtectedCover(CoverSubsystem);
		break;
	case ESquadUnitCoverState::Exposed:
		UpdateExposedCover(CoverSubsystem);
		break;
	case ESquadUnitCoverState::MovingToCover:
		UpdateMovingToCover(CoverSubsystem);
		break;
	case ESquadUnitCoverState::Assigned:
	case ESquadUnitCoverState::LeavingCover:
	case ESquadUnitCoverState::None:
	default:
		break;
	}
}

void ASquadUnit::LogCoverKeepDenied() const
{
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("RTS_COVER_KEEP_DENIED unit=%s squad_eligible=%d squad_idle=%d squad_command=%s"),
			*GetName(),
			GetIsSquadEligibleForAutomaticCover() ? 1 : 0,
			IsValid(M_SquadController) && M_SquadController->GetIsUnitIdle() ? 1 : 0,
			IsValid(M_SquadController)
				? *UEnum::GetValueAsString(M_SquadController->GetActiveCommandID())
				: TEXT("none"));
	}
}

bool ASquadUnit::GetHasLostCoverPoint(const URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	const FRTSCoverPoint& CoverPoint = M_CoverRuntimeState.AssignedCoverPoint;
	if (CoverSubsystem.GetIsCoverPointPublished(CoverPoint.PointId))
	{
		M_CoverMoveGuard.PointUnpublishedSinceWorldSeconds = -1.0f;
		return false;
	}
	const UWorld* World = GetWorld();
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	const bool bCoverObjectIsGone = CoverPoint.BlockingProviderHandle != 0 &&
		not IsValid(CoverSubsystem.ResolveBlockingProvider(CoverPoint));
	// A socket its actor took away, such as the window of a wall that fell, is given up as fast as cover whose
	// object is gone.
	const bool bCoverWasRevoked = CoverSubsystem.GetWasCoverPointRevoked(CoverPoint.PointId);
	if (bCoverObjectIsGone || bCoverWasRevoked || not IsValid(World) || not IsValid(CoverSettings))
	{
		return true;
	}
	const float WorldSeconds = World->GetTimeSeconds();
	if (M_CoverMoveGuard.PointUnpublishedSinceWorldSeconds < 0.0f)
	{
		M_CoverMoveGuard.PointUnpublishedSinceWorldSeconds = WorldSeconds;
	}
	return WorldSeconds - M_CoverMoveGuard.PointUnpublishedSinceWorldSeconds >=
		CoverSettings->M_CoverPointLossToleranceSeconds;
}

void ASquadUnit::UpdateMovingToCover(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	if (M_CoverApproachMove.bIsPlaying)
	{
		// The move replaced the walk; only a clip that does not advance needs help from here.
		const UWorld* World = GetWorld();
		if (IsValid(World) && World->GetTimeSeconds() > M_CoverApproachMove.DeadlineWorldSeconds)
		{
			FinishCoverApproachMove();
		}
		return;
	}
	// The move order walks the unit here and watches over that walk itself.
	if (M_CoverMoveGuard.bWalkBelongsToMoveCommand)
	{
		return;
	}
	const bool bPathFollowingActive = GetIsPathFollowingActive();
	if (bPathFollowingActive && not GetHasCoverStepTimedOut())
	{
		return;
	}
	// Another system stopped the controller without the completion callback: use where the unit ended up.
	if (not bPathFollowingActive)
	{
		StopCoverMovementWithoutCallback();
		FinishCoverMovement();
		return;
	}
	if (TryArriveAtCoverPointUnseen())
	{
		return;
	}
	// Still running after the deadline means the unit is circling a point it approached too fast to turn into.
	// From a standstill it heads straight for the point, so one restart resolves almost every case.
	if (not M_CoverMoveGuard.bHasRestartedApproach)
	{
		StopCoverMovementWithoutCallback();
		M_CoverMoveGuard.bHasRestartedApproach = true;
		if (not StartCoverMovement())
		{
			ClearCoverStateInternal(false);
		}
		return;
	}
	AbandonUnreachableCoverPoint();
}

bool ASquadUnit::TryArriveAtCoverPointUnseen()
{
	using namespace SquadUnitCoverMoveStatics;
	UWorld* World = GetWorld();
	const USkeletalMeshComponent* UnitMesh = GetMesh();
	if (not IsValid(World) || not IsValid(UnitMesh) || not GetIsValidAISquadUnit())
	{
		return false;
	}
	const FVector EntryLocation = GetCoverEntryLocation();
	// A soldier who stands still is held up by something, and that is no reason to put him behind it.
	const bool bRunsPastThePoint = GetVelocity().Size2D() > MinimumExpectedSpeed && GetIsOnFloorOf(EntryLocation) &&
		FVector::Dist2D(GetActorLocation(), EntryLocation) <= MaximumUnseenArrivalDistance;
	const bool bWasSeen = GetWasSquadUnitMeshRecentlySeenByAnyPlayer(UnitMesh, UnseenArrivalToleranceSeconds);
	if (not bRunsPastThePoint || bWasSeen)
	{
		UE_LOG(LogRTSSquadUnitCover, Verbose, TEXT("Unseen cover arrival of %s refused; seen=%d distance_cm=%.0f speed=%.0f."),
		       *GetName(), bWasSeen ? 1 : 0, FVector::Dist2D(GetActorLocation(), EntryLocation),
		       GetVelocity().Size2D());
		return false;
	}
	FVector NavigationHitLocation = FVector::ZeroVector;
	if (UNavigationSystemV1::NavigationRaycast(
		World,
		GetNavAgentLocation(),
		EntryLocation,
		NavigationHitLocation,
		M_AISquadUnit->GetDefaultNavigationFilterClass(),
		M_AISquadUnit))
	{
		UE_LOG(LogRTSSquadUnitCover, Verbose, TEXT("Unseen cover arrival of %s refused; no clear line on the navmesh."),
		       *GetName());
		return false;
	}
	UE_LOG(LogRTSSquadUnitCover, Verbose, TEXT("Unseen cover arrival of %s; distance_cm=%.0f restarted=%d."),
	       *GetName(), FVector::Dist2D(GetActorLocation(), EntryLocation),
	       M_CoverMoveGuard.bHasRestartedApproach ? 1 : 0);
	StopCoverMovementWithoutCallback();
	PlaceUnseenUnitOnPlannedPosition(EntryLocation);
	FinishCoverMovement();
	return true;
}

void ASquadUnit::StopCoverMovementWithoutCallback()
{
	M_CoverMoveRequestID = FAIRequestID::InvalidRequest;
	if (not GetIsValidAISquadUnit())
	{
		return;
	}
	// Unbound first so the abort cannot reach the command-completion switch of an idle or attacking unit.
	M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
	M_AISquadUnit->StopMovement();
}

void ASquadUnit::AbandonUnreachableCoverPoint()
{
	const int64 UnreachablePointId = M_CoverRuntimeState.AssignedCoverPoint.PointId;
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("Cover movement of %s abandoned; distance_cm=%.0f speed=%.0f point=%lld type=%s point_location=\"%s\" unit_location=\"%s\"."),
			*GetName(),
			FVector::Dist2D(GetActorLocation(), M_CoverRuntimeState.AssignedCoverPoint.Location),
			GetVelocity().Size2D(),
			UnreachablePointId,
			*UEnum::GetValueAsString(M_CoverRuntimeState.AssignedCoverPoint.CoverType),
			*M_CoverRuntimeState.AssignedCoverPoint.Location.ToString(),
			*GetActorLocation().ToString());
	}
	if (const UWorld* World = GetWorld())
	{
		if (URTSCoverFinderWorldSubsystem* CoverSubsystem = World->GetSubsystem<URTSCoverFinderWorldSubsystem>())
		{
			CoverSubsystem->ReportCoverPointUnreachable(UnreachablePointId);
		}
	}
	ClearCoverState();
}

bool ASquadUnit::GetCanUseAutomaticCover() const
{
	if (GetIsPathFollowingActive() || not GetIsSquadEligibleForAutomaticCover())
	{
		return false;
	}
	if (M_ActiveCommand == EAbilityID::IdAttack)
	{
		return GetIsValidWeapon() && M_InfantryWeapon->GetIsCurrentTargetInRange();
	}
	if (M_ActiveCommand != EAbilityID::IdIdle)
	{
		return false;
	}
	// Soldiers without a squad (cinematic actors) count as idle; quiet check, the missing squad is expected there.
	return not GetHasSquadController() || M_SquadController->GetIsUnitIdle();
}

bool ASquadUnit::GetMayKeepAutomaticCover() const
{
	if (not GetIsSquadEligibleForAutomaticCover())
	{
		return false;
	}
	// An attack order arrives before the weapon has registered its target, so "target in range" cannot be
	// required here. If the target really is out of range the squad starts walking, and that cancels cover.
	if (M_ActiveCommand == EAbilityID::IdAttack)
	{
		return true;
	}
	// Ground is only fired at in the open, except by the crew of a trench gun that took the order: he fires it from
	// the gun and stays at it.
	const ARTSTrenchModification* TrenchPosition = GetOperatedTrenchPosition();
	if (M_ActiveCommand == EAbilityID::IdAttackGround && IsValid(TrenchPosition) &&
		TrenchPosition->GetHasAttackGroundOrder())
	{
		return true;
	}
	if (M_ActiveCommand != EAbilityID::IdIdle)
	{
		return false;
	}
	if (not GetIsValidSquadController() || M_SquadController->GetIsUnitIdle())
	{
		return true;
	}
	// The squad received an attack order that has not reached this unit yet, or is still on the move order this
	// unit finished ahead of its squad mates. Giving the point up now would only make the unit walk back into it
	// a moment later; whatever the squad does next cancels cover itself when it sets this unit moving.
	// A heal order only moves the squad's medics; their squad mates stay where they are.
	// The order to enter cover and hold is carried out by this very cover.
	const EAbilityID SquadCommand = M_SquadController->GetActiveCommandID();
	return SquadCommand == EAbilityID::IdAttack || SquadCommand == EAbilityID::IdMove ||
		SquadCommand == EAbilityID::IdHeal || SquadCommand == EAbilityID::IdEnterCoverAndHold;
}

bool ASquadUnit::GetMayRelocateFromCoverForStress() const
{
	return not GetIsOperatingEmplacement();
}

bool ASquadUnit::GetIsSquadOnHoldPosition() const
{
	// Silent: polled on tactical updates, and a unit without a squad has no stance to respect.
	return IsValid(M_SquadController) &&
		M_SquadController->GetEngagementStance() == ERTSAggroBehaviour::Stance_HoldPosition;
}

bool ASquadUnit::TryEnterNearbyCoverOnOrder()
{
	if (not IsUnitAlive() || not GetIsSquadEligibleForAutomaticCover())
	{
		return false;
	}
	if (M_CoverRuntimeState.GetHasAssignment())
	{
		return true;
	}
	const UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	if (not IsValid(CoverSubsystem))
	{
		return false;
	}
	// The order outranks where an earlier move preview put this soldier.
	ClearPlayerPlannedPosition();
	FVector TargetLocation = FVector::ZeroVector;
	bool bTargetIsAttackOrder = false;
	AActor* TargetActor = GetCoverJudgementTarget(TargetLocation, bTargetIsAttackOrder);
	return TryReserveAndWalkToCover(*CoverSubsystem, TargetActor, TargetLocation);
}

bool ASquadUnit::TryEnterNearestCover()
{
	if (not IsUnitAlive() || not GetIsSquadEligibleForAutomaticCover() ||
		M_CoverRuntimeState.GetHasAssignment())
	{
		return false;
	}

	const UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	if (not IsValid(CoverSubsystem))
	{
		return false;
	}

	ClearPlayerPlannedPosition();
	return TryReserveAndWalkToCover(*CoverSubsystem, nullptr, FVector::ZeroVector);
}

bool ASquadUnit::GetIsOnItsWayIntoCover() const
{
	return M_CoverRuntimeState.GetHasAssignment() && not M_CoverRuntimeState.GetIsOccupyingCover();
}

bool ASquadUnit::GetMayKeepFiringWhileSquadClosesRange() const
{
	const bool bIsAttackingActor = M_ActiveCommand == EAbilityID::IdAttack && IsValid(M_TargetActor);
	const bool bIsAttackingGround = M_ActiveCommand == EAbilityID::IdAttackGround;
	// The crew of a trench gun that took the ground order fires it from the gun; a squadmate who has to walk closer
	// does not take him along.
	const ARTSTrenchModification* TrenchPosition = GetOperatedTrenchPosition();
	if (bIsAttackingGround && IsValid(TrenchPosition) && TrenchPosition->GetHasAttackGroundOrder())
	{
		return true;
	}
	if (not (bIsAttackingActor || bIsAttackingGround) || not GetIsValidWeapon())
	{
		return false;
	}
	// A unit that cannot engage the ordered target from its cover point gives the point up through the cover
	// update, unless it is a trench; a unit walking into cover goes to a point inside weapon range.
	const bool bWeaponIsOnOrderedTarget = bIsAttackingGround || M_InfantryWeapon->GetCurrentTargetActor() == M_TargetActor;
	if (bWeaponIsOnOrderedTarget && M_InfantryWeapon->GetIsCurrentTargetInRange())
	{
		return true;
	}
	// The trench may hide the ordered target from his weapon; he only walks with the squad once it is out of range.
	return bIsAttackingActor && GetIsHoldingTrenchCover() &&
		FVector::DistSquared(GetActorLocation(), M_TargetActor->GetActorLocation()) <=
		FMath::Square(M_InfantryWeapon->GetMaxWeaponRange());
}

bool ASquadUnit::GetIsCoverPointRejectedForTarget(const int64 PointId) const
{
	const UWorld* World = GetWorld();
	return PointId != 0 && PointId == M_CoverMoveGuard.RejectedPointId && IsValid(World) &&
		World->GetTimeSeconds() < M_CoverMoveGuard.RejectedPointExpiryWorldSeconds;
}

bool ASquadUnit::GetCanAutoTargetFromHeldCover(const FVector& TargetLocation) const
{
	// An asynchronous weapon search may have started before this Merge.
	if (M_ActiveCommand == EAbilityID::IdPDMerge)
	{
		return false;
	}
	if (not GetIsHoldingTrenchCover())
	{
		return true;
	}
	const UWorld* World = GetWorld();
	const URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	// Silent: without the cover service there is no arc to keep to.
	if (not IsValid(CoverSubsystem))
	{
		return true;
	}
	return FRTSCombatCoverScoring::GetCanAimAt(
		M_CoverRuntimeState.AssignedCoverPoint,
		TargetLocation,
		CoverSubsystem->BuildCombatCoverSettings());
}

void ASquadUnit::LeaveCoverUnusableAgainstTarget(const TCHAR* Reason)
{
	constexpr float RejectedPointSeconds = 12.0f;
	const UWorld* World = GetWorld();
	M_CoverMoveGuard.RejectedPointId = M_CoverRuntimeState.AssignedCoverPoint.PointId;
	M_CoverMoveGuard.RejectedPointExpiryWorldSeconds = IsValid(World)
		? World->GetTimeSeconds() + RejectedPointSeconds
		: 0.0f;
	LeaveCoverForReason(Reason);
}

bool ASquadUnit::GetIsSquadEligibleForAutomaticCover() const
{
	if (bM_IsInParachuteDrop)
	{
		return false;
	}
	// Silent: polled for every unit on every tactical update, and a unit without a squad has no restriction.
	if (not IsValid(M_SquadController))
	{
		return true;
	}
	// Team weapon crews are positioned by their weapon and must not wander off to nearby cover; ability preview
	// targets stand where the preview put them.
	if (M_SquadController->GetSquadAlreadyHasTeamWeapon() || M_SquadController->GetIsAutomaticCoverBlocked())
	{
		return false;
	}
	const UCargoSquad* CargoSquad = M_SquadController->FindComponentByClass<UCargoSquad>();
	return not IsValid(CargoSquad) || not CargoSquad->GetIsInsideCargo();
}

bool ASquadUnit::GetIsCoverSearchOnCooldown() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) && World->GetTimeSeconds() < M_CoverMoveGuard.NextSearchWorldSeconds;
}

void ASquadUnit::DelayNextCoverSearch(const float DelaySeconds)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	M_CoverMoveGuard.NextSearchWorldSeconds = FMath::Max(
		M_CoverMoveGuard.NextSearchWorldSeconds,
		World->GetTimeSeconds() + DelaySeconds);
}

bool ASquadUnit::GetIsCoverAnimationOutOfSync() const
{
	// Silent: a unit without an animation instance has no pose that could disagree with its cover state.
	if (not M_CoverRuntimeState.GetIsOccupyingCover() || not IsValid(AnimBp_SquadUnit))
	{
		return false;
	}
	// An interrupted cover montage clears the animation runtime; without this the weapon would stay blocked.
	return not AnimBp_SquadUnit->GetIsCoverAnimationActive();
}

void ASquadUnit::TryStartAutomaticCover(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	FVector TargetLocation = FVector::ZeroVector;
	bool bTargetIsAttackOrder = false;
	AActor* TargetActor = GetCoverJudgementTarget(TargetLocation, bTargetIsAttackOrder);
	constexpr float FailedSearchRetrySeconds = 3.0f;
	if (not IsValid(TargetActor) && TryUsePlayerPlannedPosition(CoverSubsystem))
	{
		return;
	}
	// A unit in a firefight whose weapon is between targets would otherwise grab the nearest point with no
	// regard for where the enemy is, and give it up again as soon as the next target is registered.
	if (not IsValid(TargetActor) && GetIsUnitInCombat())
	{
		DelayNextCoverSearch(FailedSearchRetrySeconds);
		return;
	}
	TryReserveAndWalkToCover(CoverSubsystem, TargetActor, TargetLocation);
}

bool ASquadUnit::TryReserveAndWalkToCover(
	URTSCoverFinderWorldSubsystem& CoverSubsystem,
	AActor* TargetActor,
	const FVector& TargetLocation)
{
	constexpr float FailedSearchRetrySeconds = 3.0f;
	// With a target the point is picked by where the enemies are; without one the nearest point will do.
	FRTSCoverPoint CoverPoint;
	const bool bReservedPoint = IsValid(TargetActor)
		? CoverSubsystem.TryReserveCombatCoverPoint(
			*this,
			*TargetActor,
			BuildCombatCoverThreats(*TargetActor, TargetLocation),
			GetCombatCoverWeaponRange(),
			nullptr,
			CoverPoint)
		: CoverSubsystem.TryReserveBestCoverPoint(*this, nullptr, TargetLocation, CoverPoint);
	if (not bReservedPoint)
	{
		DelayNextCoverSearch(FailedSearchRetrySeconds);
		return false;
	}
	const ESquadUnitCoverUseReason UseReason = IsValid(TargetActor)
		? ESquadUnitCoverUseReason::Attack
		: ESquadUnitCoverUseReason::AfterMoveCommand;
	if (not SetCoverAssignment(CoverPoint, UseReason))
	{
		CoverSubsystem.ReleaseCoverReservation(*this, CoverPoint.PointId);
		return false;
	}
	if (not StartCoverMovement())
	{
		ClearCoverStateInternal(false);
		return false;
	}
	return true;
}

float ASquadUnit::GetMaximumCoverDistanceToTarget() const
{
	return FRTSCombatCoverScoring::GetMaximumCoverDistanceToTarget(GetCombatCoverWeaponRange());
}

float ASquadUnit::GetCombatCoverWeaponRange() const
{
	return GetIsValidWeapon() ? M_InfantryWeapon->GetMaxWeaponRange() : 0.0f;
}

FRTSCombatCoverThreats ASquadUnit::BuildCombatCoverThreats(
	const AActor& TargetActor,
	const FVector& TargetLocation) const
{
	FRTSCombatCoverThreats Threats;
	Threats.PrimaryTargetLocation = TargetLocation;
	Threats.ThreatLocations.Add(TargetLocation);
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	// Silent: a unit without a squad only has its own target to hide from.
	if (not IsValid(CoverSettings) || not IsValid(M_SquadController))
	{
		return Threats;
	}
	TArray<const AActor*, TInlineAllocator<8>> KnownThreatActors;
	KnownThreatActors.Add(&TargetActor);
	const TArray<ASquadUnit*> SquadMates = M_SquadController->GetSquadUnitsChecked();
	for (const ASquadUnit* SquadMate : SquadMates)
	{
		if (Threats.ThreatLocations.Num() >= CoverSettings->M_CombatCoverMaximumThreats)
		{
			break;
		}
		if (not IsValid(SquadMate) || SquadMate == this)
		{
			continue;
		}
		FVector MateTargetLocation = FVector::ZeroVector;
		const AActor* MateTarget = SquadMate->GetCurrentCoverTarget(MateTargetLocation);
		if (not IsValid(MateTarget) || KnownThreatActors.Contains(MateTarget))
		{
			continue;
		}
		KnownThreatActors.Add(MateTarget);
		Threats.ThreatLocations.Add(MateTargetLocation);
	}
	return Threats;
}

bool ASquadUnit::GetIsSquadMateWalkingToCover() const
{
	// Silent: a unit without a squad has nobody to wait for.
	if (not IsValid(M_SquadController))
	{
		return false;
	}
	const TArray<ASquadUnit*> SquadMates = M_SquadController->GetSquadUnitsChecked();
	for (const ASquadUnit* SquadMate : SquadMates)
	{
		if (IsValid(SquadMate) && SquadMate != this &&
			SquadMate->M_CoverRuntimeState.State == ESquadUnitCoverState::MovingToCover)
		{
			return true;
		}
	}
	return false;
}

bool ASquadUnit::TryRepositionToBetterCombatCover(
	URTSCoverFinderWorldSubsystem& CoverSubsystem,
	AActor& TargetActor,
	const FVector& TargetLocation)
{
	// Units of one squad are evaluated on the same frames; the spread keeps them from all deciding together.
	constexpr float MaximumEvaluationSpreadRatio = 1.5f;
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	const UWorld* World = GetWorld();
	if (not IsValid(CoverSettings) || not CoverSettings->bM_EnableCombatCoverRepositioning || not IsValid(World))
	{
		return false;
	}
	// A squad on hold position keeps the cover it has; only its point becoming unusable makes it move.
	// No point scores better than a trench, whatever the angles to the enemy say.
	if (GetIsSquadOnHoldPosition() || GetIsHoldingTrenchCover())
	{
		return false;
	}
	const float WorldSeconds = World->GetTimeSeconds();
	if (WorldSeconds < M_CoverMoveGuard.NextCombatEvaluationWorldSeconds ||
		WorldSeconds - M_CoverMoveGuard.AssignedWorldSeconds < CoverSettings->M_CombatCoverMinimumHoldSeconds)
	{
		return false;
	}
	M_CoverMoveGuard.NextCombatEvaluationWorldSeconds = WorldSeconds +
		CoverSettings->M_CombatCoverReevaluationSeconds * FMath::FRandRange(1.0f, MaximumEvaluationSpreadRatio);
	if (GetIsSquadMateWalkingToCover())
	{
		return false;
	}
	// Copied: taking the new assignment resets the runtime state that holds the occupied point.
	const FRTSCoverPoint OccupiedPoint = M_CoverRuntimeState.AssignedCoverPoint;
	FRTSCoverPoint BetterPoint;
	if (not CoverSubsystem.TryReserveCombatCoverPoint(
		*this,
		TargetActor,
		BuildCombatCoverThreats(TargetActor, TargetLocation),
		GetCombatCoverWeaponRange(),
		&OccupiedPoint,
		BetterPoint))
	{
		return false;
	}
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("RTS_COVER_REPOSITION unit=%s from_type=%s to_type=%s walk_cm=%.0f old_target_yaw=%.0f new_target_yaw=%.0f"),
			*GetName(),
			*UEnum::GetValueAsString(OccupiedPoint.CoverType),
			*UEnum::GetValueAsString(BetterPoint.CoverType),
			FVector::Dist2D(GetActorLocation(), BetterPoint.Location),
			FRTSCombatCoverScoring::GetYawToLocationDegrees(OccupiedPoint, TargetLocation),
			FRTSCombatCoverScoring::GetYawToLocationDegrees(BetterPoint, TargetLocation));
	}
	if (not SetCoverAssignment(BetterPoint, ESquadUnitCoverUseReason::Attack))
	{
		CoverSubsystem.ReleaseCoverReservation(*this, BetterPoint.PointId);
		return true;
	}
	if (not StartCoverMovement())
	{
		ClearCoverStateInternal(false);
	}
	return true;
}

bool ASquadUnit::StartCoverMovement()
{
	if (not GetIsValidAISquadUnit())
	{
		return false;
	}
	// Same reach test as commanded moves: a tighter one makes running units circle the point instead of arriving.
	FAIMoveRequest CoverMoveRequest(GetCoverEntryLocation());
	FRTSNavigationHelpers::ConfigureMoveRequestForPartialPathFinding(CoverMoveRequest);
	CoverMoveRequest.SetAcceptanceRadius(DeveloperSettings::GamePlay::Navigation::SquadUnitAcceptanceRadius);
	CoverMoveRequest.SetReachTestIncludesAgentRadius(true);
	CoverMoveRequest.SetCanStrafe(false);
	CoverMoveRequest.SetNavigationFilter(M_AISquadUnit->GetDefaultNavigationFilterClass());
	SetCoverWeaponFireBlocked(true);
	SetCoverState(ESquadUnitCoverState::MovingToCover);
	const EPathFollowingRequestResult::Type MoveResult = M_AISquadUnit->MoveTo(CoverMoveRequest);
	if (MoveResult == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		FinishCoverMovement();
		return true;
	}
	if (MoveResult != EPathFollowingRequestResult::RequestSuccessful)
	{
		return false;
	}
	M_CoverMoveRequestID = M_AISquadUnit->GetCurrentMoveRequestID();
	if (not M_AISquadUnit->ReceiveMoveCompleted.IsAlreadyBound(this, &ASquadUnit::OnMoveCompleted))
	{
		M_AISquadUnit->ReceiveMoveCompleted.AddDynamic(this, &ASquadUnit::OnMoveCompleted);
	}
	const float DeadlineSeconds = GetCoverWalkDeadlineSeconds();
	StartCoverStepDeadline(DeadlineSeconds);
	PlanCoverApproachMove();
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("Cover movement started for %s request=%u point=%lld distance_cm=%.0f deadline_s=%.1f."),
			*GetName(),
			M_CoverMoveRequestID.GetID(),
			M_CoverRuntimeState.AssignedCoverPoint.PointId,
			FVector::Dist2D(GetActorLocation(), M_CoverRuntimeState.AssignedCoverPoint.Location),
			DeadlineSeconds);
	}
	return M_CoverMoveRequestID.IsValid();
}

float ASquadUnit::GetCoverWalkDeadlineSeconds() const
{
	const UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	const float TopSpeed = IsValid(UnitMovement) ? UnitMovement->GetMaxSpeed() : 0.0f;
	const float ExpectedSpeed = FMath::Max(
		SquadUnitCoverMoveStatics::MinimumExpectedSpeed,
		TopSpeed * SquadUnitCoverMoveStatics::ExpectedAverageSpeedRatio);
	const float WalkDistance = FVector::Dist2D(GetActorLocation(), GetCoverEntryLocation());
	// To another floor he first walks to the stairs, up to twice the length of a ruin.
	constexpr float StairsDetourCm = 3000.0f;
	const float DetourDistance = GetIsOnFloorOf(GetCoverEntryLocation()) ? 0.0f : StairsDetourCm;
	return (WalkDistance + DetourDistance) / ExpectedSpeed + SquadUnitCoverMoveStatics::ApproachGraceSeconds;
}

void ASquadUnit::PlanCoverApproachMove()
{
	using namespace SquadUnitCoverMoveStatics;
	UWorld* World = GetWorld();
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	const bool bIsLowCover = RTSCoverTypes::GetFiresFromProtectedPose(M_CoverRuntimeState.AssignedCoverPoint.CoverType);
	if (M_CoverApproachMove.bHasRolledChance || not bIsLowCover || not IsValid(World) ||
		not IsValid(CoverSettings) || not IsValid(AnimBp_SquadUnit))
	{
		return;
	}
	M_CoverApproachMove.bHasRolledChance = true;
	const int32 MoveCount = AnimBp_SquadUnit->GetCoverApproachMoveCount();
	if (MoveCount <= 0 || FMath::RandRange(1, PercentScale) > CoverSettings->M_CoverApproachMoveChancePercent)
	{
		return;
	}
	const int32 MoveIndex = FMath::RandRange(0, MoveCount - 1);
	FSquadUnitCoverApproachTravel Travel;
	const float WalkDistance = FVector::Dist2D(GetActorLocation(), M_CoverRuntimeState.AssignedCoverPoint.Location);
	if (not AnimBp_SquadUnit->TryGetCoverApproachMoveTravel(MoveIndex, Travel) ||
		WalkDistance < FVector2D(Travel.Forward, Travel.Right).Size() * ApproachMinimumRunUpRatio)
	{
		return;
	}
	M_CoverApproachMove.MoveIndex = MoveIndex;
	World->GetTimerManager().SetTimer(
		M_CoverApproachMove.WatchTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			TickCoverApproachWatch();
		}),
		ApproachWatchTickSeconds,
		true);
}

void ASquadUnit::CorrectCoverApproachMoveTravel()
{
	using namespace SquadUnitCoverMoveStatics;
	// Silent: the move ends through its own callback or its deadline when the animation instance is gone.
	if (not IsValid(AnimBp_SquadUnit))
	{
		return;
	}
	// The unit optimizer may hand out a coarse movement tick again while the move plays.
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	if (IsValid(UnitMovement) && UnitMovement->GetComponentTickInterval() > 0.0f)
	{
		M_CoverApproachMove.MovementTickIntervalBeforeMove = UnitMovement->GetComponentTickInterval();
		UnitMovement->SetComponentTickInterval(0.0f);
	}
	const float RemainingClipTravel = AnimBp_SquadUnit->GetCoverApproachMoveRemainingTravel();
	if (RemainingClipTravel < ApproachMinimumTravelToCorrect)
	{
		return;
	}
	const float RemainingDistance = FVector::Dist2D(GetActorLocation(), M_CoverRuntimeState.AssignedCoverPoint.Location);
	SetAnimRootMotionTranslationScale(FMath::Clamp(
		RemainingDistance / RemainingClipTravel,
		ApproachMinimumCorrectionScale,
		ApproachMaximumCorrectionScale));
}

void ASquadUnit::TickCoverApproachWatch()
{
	using namespace SquadUnitCoverMoveStatics;
	if (M_CoverApproachMove.bIsPlaying)
	{
		CorrectCoverApproachMoveTravel();
		return;
	}
	FSquadUnitCoverApproachTravel Travel;
	const bool bStillWalkingToCover = M_CoverRuntimeState.State == ESquadUnitCoverState::MovingToCover &&
		not M_CoverApproachMove.bIsPlaying && IsValid(AnimBp_SquadUnit) &&
		AnimBp_SquadUnit->TryGetCoverApproachMoveTravel(M_CoverApproachMove.MoveIndex, Travel);
	if (not bStillWalkingToCover)
	{
		StopCoverApproachMove();
		return;
	}
	const FVector ToCoverPoint = M_CoverRuntimeState.AssignedCoverPoint.Location - GetActorLocation();
	const float DistanceToCoverPoint = ToCoverPoint.Size2D();
	const float TravelLength = FVector2D(Travel.Forward, Travel.Right).Size();
	if (DistanceToCoverPoint > TravelLength * ApproachMaximumTravelScale)
	{
		return;
	}
	// Closer than the clip can be shortened to: the moment has passed and the unit walks in.
	if (DistanceToCoverPoint < TravelLength * ApproachMinimumTravelScale)
	{
		StopCoverApproachMove();
		return;
	}
	const FVector ApproachDirection = ToCoverPoint.GetSafeNormal2D();
	if (GetCanApproachCoverInStraightLine(ApproachDirection))
	{
		StartCoverApproachMove(Travel, DistanceToCoverPoint, ApproachDirection);
	}
}

bool ASquadUnit::GetCanApproachCoverInStraightLine(const FVector& ApproachDirection) const
{
	using namespace SquadUnitCoverMoveStatics;
	UWorld* World = GetWorld();
	const FRTSCoverPoint& CoverPoint = M_CoverRuntimeState.AssignedCoverPoint;
	const FVector UnitFeetLocation = GetNavAgentLocation();
	const FVector Velocity = GetVelocity();
	const bool bRunsAtThePoint = Velocity.Size2D() >= ApproachMinimumSpeed &&
		FVector::DotProduct(Velocity.GetSafeNormal2D(), ApproachDirection) >= ApproachMinimumHeadingAlignment;
	const bool bComesFromBehindTheCover = FVector::DotProduct(
		ApproachDirection,
		-CoverPoint.CoverNormal.GetSafeNormal2D()) >= ApproachMinimumCoverFacingAlignment;
	const bool bIsLevelEnough = FMath::Abs(CoverPoint.Location.Z - UnitFeetLocation.Z) <= ApproachMaximumHeightDifference;
	const USkeletalMeshComponent* UnitMesh = GetMesh();
	const bool bIsSeen = IsValid(UnitMesh) &&
		GetWasSquadUnitMeshRecentlySeenByAnyPlayer(UnitMesh, ApproachRecentlyRenderedSeconds);
	// Silent: a unit without a controller is not walking to cover in the first place.
	if (not IsValid(World) || not bRunsAtThePoint || not bComesFromBehindTheCover || not bIsLevelEnough ||
		not bIsSeen || not IsValid(M_AISquadUnit))
	{
		return false;
	}
	// The whole line must be navmesh: no wall, ledge or hole between the unit and its point.
	FVector NavigationHitLocation = FVector::ZeroVector;
	if (UNavigationSystemV1::NavigationRaycast(
		World,
		UnitFeetLocation,
		CoverPoint.Location,
		NavigationHitLocation,
		M_AISquadUnit->GetDefaultNavigationFilterClass(),
		M_AISquadUnit))
	{
		return false;
	}
	// And nothing solid that the navmesh ignores, such as a low object, may stand on it.
	const FVector TraceLift = FVector::UpVector * ApproachObstacleTraceHeight;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CoverApproachMove), false, this);
	FHitResult ObstacleHit;
	return not World->LineTraceSingleByObjectType(
		ObstacleHit,
		UnitFeetLocation + TraceLift,
		CoverPoint.Location + TraceLift,
		FCollisionObjectQueryParams(ECC_WorldStatic),
		QueryParams);
}

void ASquadUnit::StartCoverApproachMove(
	const FSquadUnitCoverApproachTravel& Travel,
	const float DistanceToCoverPoint,
	const FVector& ApproachDirection)
{
	using namespace SquadUnitCoverMoveStatics;
	UWorld* World = GetWorld();
	const float TravelLength = FVector2D(Travel.Forward, Travel.Right).Size();
	if (not IsValid(World) || not IsValid(AnimBp_SquadUnit) || TravelLength <= KINDA_SMALL_NUMBER)
	{
		StopCoverApproachMove();
		return;
	}
	// Stops whichever walk brought the unit here. When that was the walk of a move order, the move now stands
	// in for it and the order is reported done when the move is over.
	StopCoverMovementWithoutCallback();
	if (M_CoverMoveGuard.bWalkBelongsToMoveCommand)
	{
		M_CoverMoveGuard.bWalkBelongsToMoveCommand = false;
		M_CoverApproachMove.bReplacedMoveCommandWalk = true;
		M_PlannedMoveRequestID = FAIRequestID::InvalidRequest;
	}
	SetCoverWeaponFireBlocked(true);
	// Turned so that the clip's own travel, sideways drift included, points at the cover point.
	const float TravelYawDegrees = FMath::RadiansToDegrees(FMath::Atan2(Travel.Right, Travel.Forward));
	SetActorRotation(FRotator(0.0f, ApproachDirection.Rotation().Yaw - TravelYawDegrees, 0.0f));
	const float TravelScale = DistanceToCoverPoint / TravelLength;
	SetAnimRootMotionTranslationScale(TravelScale);
	M_CoverApproachMove.bIsPlaying = true;
	M_CoverApproachMove.DeadlineWorldSeconds = World->GetTimeSeconds() + Travel.Seconds + TransitionDeadlineMarginSeconds;
	// With a coarse movement tick the mesh advances the clip in between as well: the move would run fast and
	// lose most of its travel.
	if (UCharacterMovementComponent* UnitMovement = GetCharacterMovement())
	{
		M_CoverApproachMove.MovementTickIntervalBeforeMove = UnitMovement->GetComponentTickInterval();
		UnitMovement->SetComponentTickInterval(0.0f);
	}
	AnimBp_SquadUnit->OnCoverApproachMoveEnded.BindUObject(this, &ASquadUnit::FinishCoverApproachMove);
	if (not AnimBp_SquadUnit->PlayCoverApproachMove(M_CoverApproachMove.MoveIndex))
	{
		// Ends the same way as a move that was cut short at once: the rest is walked.
		FinishCoverApproachMove();
		return;
	}
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("RTS_COVER_APPROACH_MOVE started unit=%s move=%d type=%s distance_cm=%.0f clip_travel_cm=%.0f scale=%.2f seconds=%.2f"),
			*GetName(),
			M_CoverApproachMove.MoveIndex,
			*UEnum::GetValueAsString(M_CoverRuntimeState.AssignedCoverPoint.CoverType),
			DistanceToCoverPoint,
			TravelLength,
			TravelScale,
			Travel.Seconds);
	}
}

void ASquadUnit::FinishCoverApproachMove()
{
	if (not M_CoverApproachMove.bIsPlaying)
	{
		return;
	}
	StopCoverApproachMove();
	if (M_CoverRuntimeState.State != ESquadUnitCoverState::MovingToCover)
	{
		return;
	}
	const float DistanceToCoverPoint = FVector::Dist2D(
		GetActorLocation(),
		M_CoverRuntimeState.AssignedCoverPoint.Location);
	const bool bArrived = DistanceToCoverPoint <= SquadUnitCoverMoveStatics::MaximumOccupancyDistance &&
		GetIsOnFloorOf(M_CoverRuntimeState.AssignedCoverPoint.Location);
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("RTS_COVER_APPROACH_MOVE ended unit=%s residual_cm=%.0f arrived=%d"),
			*GetName(),
			DistanceToCoverPoint,
			bArrived ? 1 : 0);
	}
	const bool bReplacedMoveCommandWalk = M_CoverApproachMove.bReplacedMoveCommandWalk;
	M_CoverApproachMove.bReplacedMoveCommandWalk = false;
	if (bArrived)
	{
		M_CoverApproachMove.bArrivedByMove = true;
		EnterAssignedCover();
	}
	// Cut short, for example on a slope: the rest is walked.
	else if (not StartCoverMovement())
	{
		ClearCoverStateInternal(false);
	}
	// Last, because the squad may answer with its next order, and that order decides about this cover.
	if (bReplacedMoveCommandWalk)
	{
		OnCommandComplete();
	}
}

void ASquadUnit::StopCoverApproachMove()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CoverApproachMove.WatchTimerHandle);
	}
	M_CoverApproachMove.MoveIndex = INDEX_NONE;
	if (not M_CoverApproachMove.bIsPlaying)
	{
		return;
	}
	M_CoverApproachMove.bIsPlaying = false;
	SetAnimRootMotionTranslationScale(1.0f);
	if (UCharacterMovementComponent* UnitMovement = GetCharacterMovement())
	{
		UnitMovement->SetComponentTickInterval(M_CoverApproachMove.MovementTickIntervalBeforeMove);
	}
	// Silent: a unit without an animation instance never started a move.
	if (IsValid(AnimBp_SquadUnit))
	{
		AnimBp_SquadUnit->OnCoverApproachMoveEnded.Unbind();
		AnimBp_SquadUnit->StopCoverApproachMove();
	}
}

void ASquadUnit::FinishCoverMovement()
{
	M_CoverMoveRequestID = FAIRequestID::InvalidRequest;
	const float DistanceToEntry = FVector::Dist2D(GetActorLocation(), GetCoverEntryLocation());
	if (DistanceToEntry <= SquadUnitCoverMoveStatics::MaximumOccupancyDistance && GetIsOnFloorOf(GetCoverEntryLocation()))
	{
		EnterAssignedCover();
		return;
	}
	AbandonUnreachableCoverPoint();
}

void ASquadUnit::EnterAssignedCover()
{
	M_CoverMoveRequestID = FAIRequestID::InvalidRequest;
	const FVector CoverFacingDirection = -M_CoverRuntimeState.AssignedCoverPoint.CoverNormal.GetSafeNormal2D();
	if (not CoverFacingDirection.IsNearlyZero())
	{
		SetActorRotation(CoverFacingDirection.Rotation());
	}
	if (UWorld* World = GetWorld())
	{
		if (URTSCoverFinderWorldSubsystem* CoverSubsystem = World->GetSubsystem<URTSCoverFinderWorldSubsystem>())
		{
			IgnoreCoverObstaclesWithWeapon(*CoverSubsystem);
		}
	}
	StartCoverStepDeadline(SquadUnitCoverMoveStatics::MaximumEnterRequestSeconds);
	SetCoverState(ESquadUnitCoverState::EnteringCover);
	// A unit that arrived on a move order may still have been firing on the way.
	SetCoverWeaponFireBlocked(true);
	SnapToCoverSocketIfWanted();
	// An approach move ends on the point itself; the enter clip it replaces would have started a step away.
	AlignCapsuleToCoverLocation(
		M_CoverApproachMove.bArrivedByMove
			? M_CoverRuntimeState.AssignedCoverPoint.GetHoldLocation()
			: GetCoverEnterClipStartLocation(),
		SquadUnitCoverMoveStatics::ArrivalSettleSeconds);
	if (not M_CoverCapsuleSlide.bIsActive)
	{
		UpdateEnteringCover();
	}
}

void ASquadUnit::UpdateEnteringCover()
{
	if (not GetIsValidAnimBpSquadUnit())
	{
		PlaceCapsuleAtCoverLocation(M_CoverRuntimeState.AssignedCoverPoint.GetHoldLocation());
		SetCoverState(ESquadUnitCoverState::Protected);
		return;
	}
	// Once the animation owns the entry, OnCoverAnimActionChanged finishes it; before that the unit is still
	// sliding onto the clip's start position.
	if (AnimBp_SquadUnit->GetIsCoverAnimationActive() || M_CoverCapsuleSlide.bIsActive)
	{
		return;
	}
	// The walk pose is still active on the frame the cover move completes, so the request is repeated until accepted.
	RequestCoverEnterAnimation();
	if (GetHasCoverStepTimedOut() && not AnimBp_SquadUnit->GetIsCoverAnimationActive())
	{
		LeaveCoverForReason(TEXT("animation never accepted the cover pose"));
	}
}

void ASquadUnit::RequestCoverEnterAnimation()
{
	const ESquadIdleAnimationPose CoverPose = GetAssignedCoverAnimationPose();
	// Without room for the clip's travel he walked onto the point itself, as after an approach move.
	const FRTSCoverPoint& CoverPoint = M_CoverRuntimeState.AssignedCoverPoint;
	const FVector ClipStart = CoverPoint.Location + GetCoverLocalOffsetInWorld(CoverPoint, AnimBp_SquadUnit->GetCoverEnterStartOffset(CoverPose));
	const bool bSkipEnterClip = M_CoverApproachMove.bArrivedByMove || not GetHasRoomForCoverEnterClip(CoverPoint, ClipStart);
	const bool bEnterMontageStarted = AnimBp_SquadUnit->EnterCover(CoverPose, bSkipEnterClip);
	if (not bEnterMontageStarted)
	{
		return;
	}
	// A clip without extracted root motion shows its travel as a mesh offset that starts on frame one, so the
	// capsule goes to the cover point now and the mesh visually stays where the unit stopped.
	if (not AnimBp_SquadUnit->GetDoesCoverEnterMontageMoveCapsule(CoverPose))
	{
		PlaceCapsuleAtCoverLocation(M_CoverRuntimeState.AssignedCoverPoint.GetHoldLocation());
	}
	StartCoverTransitionDeadline();
}

void ASquadUnit::StartCoverTransitionDeadline()
{
	if (not GetIsValidAnimBpSquadUnit())
	{
		return;
	}
	StartCoverStepDeadline(
		AnimBp_SquadUnit->GetActiveCoverMontageSeconds() +
		SquadUnitCoverMoveStatics::TransitionDeadlineMarginSeconds);
}

void ASquadUnit::SyncCoverStateWithAnimation()
{
	// Silent: units without an animation instance advance their cover state directly.
	if (not IsValid(AnimBp_SquadUnit))
	{
		return;
	}
	// Montages do not advance on meshes that are not rendered; gameplay must not wait for them forever.
	if (AnimBp_SquadUnit->GetIsCoverTransitionMontageActive() && GetHasCoverStepTimedOut())
	{
		if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
		{
			UE_LOG(
				LogRTSSquadUnitCover,
				Verbose,
				TEXT("Cover transition %s of %s did not finish in time and was completed by the unit."),
				*UEnum::GetValueAsString(AnimBp_SquadUnit->GetCoverAnimAction()),
				*GetName());
		}
		AnimBp_SquadUnit->ForceCompleteCoverTransition();
	}
	OnCoverAnimActionChanged(AnimBp_SquadUnit->GetCoverAnimAction());

	// Other units brushing past can nudge a resting capsule off its spot; put it back so lane checks stay true.
	float SettledCapsuleError = 0.0f;
	if (not TryGetSettledCoverCapsuleError(SettledCapsuleError) ||
		SettledCapsuleError <= SquadUnitCoverMoveStatics::MaximumRestingCapsuleError)
	{
		return;
	}
	const bool bIsExposed = M_CoverRuntimeState.State == ESquadUnitCoverState::Exposed;
	AlignCapsuleToCoverLocation(
		bIsExposed ? GetCoverExposedLocation() : M_CoverRuntimeState.AssignedCoverPoint.GetHoldLocation(),
		SquadUnitCoverMoveStatics::ReconcileSlideSeconds);
}

void ASquadUnit::OnCoverAnimActionChanged(const ESquadCoverAnimAction NewAction)
{
	if (not M_CoverRuntimeState.GetHasAssignment())
	{
		return;
	}
	switch (NewAction)
	{
	case ESquadCoverAnimAction::Protected:
		OnCoverAnimReachedProtected();
		break;
	case ESquadCoverAnimAction::Exposed:
		OnCoverAnimReachedExposed();
		break;
	default:
		break;
	}
}

void ASquadUnit::OnCoverAnimReachedProtected()
{
	const bool bWasExposed = M_CoverRuntimeState.State == ESquadUnitCoverState::Exposed;
	if (not bWasExposed && M_CoverRuntimeState.State != ESquadUnitCoverState::EnteringCover)
	{
		return;
	}
	const FVector HoldLocation = M_CoverRuntimeState.AssignedCoverPoint.GetHoldLocation();
	LogCoverAlignmentResidual(bWasExposed ? TEXT("returned") : TEXT("entered"), HoldLocation);
	AlignCapsuleToCoverLocation(HoldLocation, SquadUnitCoverMoveStatics::ReconcileSlideSeconds);
	if (bWasExposed)
	{
		M_CoverValidatedTarget.Reset();
		const UWorld* World = GetWorld();
		const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
		M_CoverMoveGuard.EarliestExposeWorldSeconds = IsValid(World) && IsValid(CoverSettings)
			? World->GetTimeSeconds() + CoverSettings->M_StandingCoverMinimumHiddenSeconds
			: 0.0f;
	}
	SetCoverState(ESquadUnitCoverState::Protected);
}

void ASquadUnit::OnCoverAnimReachedExposed()
{
	if (M_CoverRuntimeState.State != ESquadUnitCoverState::Protected)
	{
		return;
	}
	M_CoverMoveGuard.ExposedWithoutTargetSinceWorldSeconds = -1.0f;
	const FVector ExposedLocation = GetCoverExposedLocation();
	LogCoverAlignmentResidual(TEXT("exposed"), ExposedLocation);
	AlignCapsuleToCoverLocation(ExposedLocation, SquadUnitCoverMoveStatics::ReconcileSlideSeconds);
	SetCoverState(ESquadUnitCoverState::Exposed);
	SetCoverWeaponFireBlocked(not M_CoverValidatedTarget.IsValid());
}

void ASquadUnit::LogCoverAlignmentResidual(const TCHAR* ReachedPose, const FVector& ExpectedLocation) const
{
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		// What the clip left over, in the soldier's cover frame: the amount to add to that clip's designer offset.
		const FVector Residual = GetActorLocation() - ExpectedLocation;
		const FVector TowardCoverDirection = -M_CoverRuntimeState.AssignedCoverPoint.CoverNormal.GetSafeNormal2D();
		const FVector RightDirection = FVector::CrossProduct(FVector::UpVector, TowardCoverDirection);
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("RTS_COVER_ALIGNMENT unit=%s type=%s reached=%s residual_toward_cover_cm=%.1f residual_right_cm=%.1f"),
			*GetName(),
			*UEnum::GetValueAsString(M_CoverRuntimeState.AssignedCoverPoint.CoverType),
			ReachedPose,
			FVector::DotProduct(Residual, TowardCoverDirection),
			FVector::DotProduct(Residual, RightDirection));
	}
}

FVector ASquadUnit::GetCoverLocalOffsetInWorld(
	const FRTSCoverPoint& CoverPoint,
	const FSquadUnitCoverLocalOffset& LocalOffset) const
{
	// The normal points from the cover to the soldier, so a soldier facing the cover looks against it.
	const FVector TowardCoverDirection = -CoverPoint.CoverNormal.GetSafeNormal2D();
	const FVector RightDirection = FVector::CrossProduct(FVector::UpVector, TowardCoverDirection);
	return TowardCoverDirection * LocalOffset.TowardCover + RightDirection * LocalOffset.Right;
}

FVector ASquadUnit::GetCoverEntryLocation() const
{
	return GetCoverEntryLocationForPoint(M_CoverRuntimeState.AssignedCoverPoint);
}

FVector ASquadUnit::GetCoverEnterClipStartLocation() const
{
	const FRTSCoverPoint& CoverPoint = M_CoverRuntimeState.AssignedCoverPoint;
	// The clip travels from its start to where the point is held, which a socket point moves off the navmesh.
	return GetCoverEntryLocationForPoint(CoverPoint) + (CoverPoint.GetHoldLocation() - CoverPoint.Location);
}

void ASquadUnit::SnapToCoverSocketIfWanted()
{
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	if (not M_CoverRuntimeState.AssignedCoverPoint.bSnapSoldierToSocket || not IsValid(UnitMovement))
	{
		return;
	}
	// A walking capsule would be pushed back up onto whatever floor lies over the socket.
	UnitMovement->StopMovementImmediately();
	UnitMovement->DisableMovement();
	M_CoverMoveGuard.bIsSnappedToCoverSocket = true;
	NotifyCoverSocketSource(true);
}

void ASquadUnit::NotifyCoverSocketSource(const bool bIsOnSocket)
{
	const UWorld* World = GetWorld();
	const URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	// Silent: during world teardown there is nobody left to tell.
	if (not IsValid(CoverSubsystem))
	{
		return;
	}
	IRTSCoverSocketSource* SocketSource = Cast<IRTSCoverSocketSource>(
		CoverSubsystem->ResolveBlockingProvider(M_CoverRuntimeState.AssignedCoverPoint));
	if (SocketSource == nullptr)
	{
		return;
	}
	SocketSource->OnSoldierCoverSocketChanged(this, bIsOnSocket);
}

void ASquadUnit::ReturnFromCoverSocket()
{
	if (not M_CoverMoveGuard.bIsSnappedToCoverSocket)
	{
		return;
	}
	M_CoverMoveGuard.bIsSnappedToCoverSocket = false;
	NotifyCoverSocketSource(false);
	const UCapsuleComponent* UnitCapsule = GetCapsuleComponent();
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	// A soldier that died on the socket stays where he fell.
	if (not IsUnitAlive() || not IsValid(UnitCapsule) || not IsValid(UnitMovement))
	{
		return;
	}
	SetActorLocation(
		M_CoverRuntimeState.AssignedCoverPoint.Location +
		FVector::UpVector * UnitCapsule->GetScaledCapsuleHalfHeight(),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
	UnitMovement->SetMovementMode(MOVE_Walking);
	UnitMovement->bForceNextFloorCheck = true;
}

void ASquadUnit::ClearPlayerPlannedPosition()
{
	M_PlayerPlannedPosition = FSquadUnitPlannedPosition();
}

void ASquadUnit::SetPlayerPlannedPosition(const FSquadUnitPlannedPosition& PlannedPosition)
{
	M_PlayerPlannedPosition = PlannedPosition;
	M_PlannedMoveRequestID = FAIRequestID::InvalidRequest;
	M_PlannedMoveWatch = FSquadUnitPlannedMoveWatch();
}

void ASquadUnit::PlaceUnseenUnitOnPlannedPosition(const FVector& ArrivalLocation)
{
	const UCapsuleComponent* UnitCapsule = GetCapsuleComponent();
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	if (not IsValid(UnitCapsule) || not IsValid(UnitMovement) || not GetIsValidAISquadUnit())
	{
		return;
	}
	// Halting also aborts the path; unbound first so that abort is not taken for the end of the command.
	M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
	UnitMovement->StopMovementImmediately();
	// Planned locations lie on the navmesh, at the soldier's feet.
	SetActorLocation(
		ArrivalLocation + FVector::UpVector * UnitCapsule->GetScaledCapsuleHalfHeight(),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
}

bool ASquadUnit::GetIsWalkOverdueNearGoal(const bool bIsWalking, const FVector& ArrivalLocation)
{
	constexpr float CirclingCheckDistance = 350.0f;
	constexpr float CirclingGraceSeconds = 0.5f;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const bool bIsNear = bIsWalking &&
		FVector::DistSquared2D(GetActorLocation(), ArrivalLocation) <= FMath::Square(CirclingCheckDistance) &&
		GetIsAtHeightOf(ArrivalLocation);
	// A unit walking straight in covers the last stretch well within this time, whatever its speed.
	const UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	const float ExpectedSpeed = FMath::Max(
		SquadUnitCoverMoveStatics::MinimumExpectedSpeed,
		(IsValid(UnitMovement) ? UnitMovement->GetMaxSpeed() : 0.0f) *
		SquadUnitCoverMoveStatics::ExpectedAverageSpeedRatio);
	const float AllowedSeconds = CirclingCheckDistance / ExpectedSpeed + CirclingGraceSeconds;
	return M_PlannedMoveWatch.NoteNearGoal(
		bIsNear, bIsNear && GetIsBehindRailing(ArrivalLocation), World->GetTimeSeconds(), AllowedSeconds);
}

bool FSquadUnitPlannedMoveWatch::NoteNearGoal(
	const bool bIsNear, const bool bIsBehindRailing, const float NowSeconds, const float AllowedSeconds)
{
	if (not bIsNear)
	{
		NearGoalSinceWorldSeconds = -1.0f;
		return false;
	}
	if (bIsBehindRailing)
	{
		return false;
	}
	if (NearGoalSinceWorldSeconds < 0.0f)
	{
		NearGoalSinceWorldSeconds = NowSeconds;
		return false;
	}
	if (NowSeconds - NearGoalSinceWorldSeconds < AllowedSeconds)
	{
		return false;
	}
	NearGoalSinceWorldSeconds = -1.0f;
	return true;
}

void ASquadUnit::UpdateUnplannedWalkArrival()
{
	using namespace SquadUnitCoverMoveStatics;
	const UPathFollowingComponent* PathFollowing = GetIsPathFollowingActive()
		? M_AISquadUnit->GetPathFollowingComponent()
		: nullptr;
	const FNavPathSharedPtr WalkPath = IsValid(PathFollowing) ? PathFollowing->GetPath() : FNavPathSharedPtr();
	// Path following itself notices a unit that overran a corner, but not one that overran the end of its path.
	// A walk to an actor ends wherever that actor is, and a walk into cover has its own deadline.
	const bool bIsOnLastStretch = WalkPath.IsValid() && not WalkPath->GetPathPoints().IsEmpty() &&
		static_cast<int32>(PathFollowing->GetNextPathIndex()) >= WalkPath->GetPathPoints().Num() - 1 &&
		not IsValid(PathFollowing->GetMoveGoal()) && not M_CoverRuntimeState.GetHasAssignment();
	const uint32 WalkRequestId = bIsOnLastStretch ? M_AISquadUnit->GetCurrentMoveRequestID().GetID() : 0;
	if (WalkRequestId != M_PlannedMoveWatch.WatchedRequestId)
	{
		M_PlannedMoveWatch.WatchedRequestId = WalkRequestId;
		M_PlannedMoveWatch.NearGoalSinceWorldSeconds = -1.0f;
	}
	const FVector ArrivalLocation = bIsOnLastStretch ? WalkPath->GetPathPoints().Last().Location : FVector::ZeroVector;
	const UCapsuleComponent* UnitCapsule = GetCapsuleComponent();
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	// A soldier who stands still is held up by something, and that is no reason to put him behind it.
	if (not GetIsWalkOverdueNearGoal(bIsOnLastStretch, ArrivalLocation) || not IsValid(UnitMovement) ||
		not IsValid(UnitCapsule) || GetVelocity().Size2D() <= MinimumExpectedSpeed)
	{
		return;
	}
	// The path stays active in both cases: it ends the ordinary way once he is on its end, and whatever command he
	// walks for hears of it as usual. From a standstill he heads straight for the end instead of swinging around it.
	UnitMovement->StopMovementKeepPathing();
	const USkeletalMeshComponent* UnitMesh = GetMesh();
	FVector NavigationHitLocation = FVector::ZeroVector;
	// Off screen the optimizer moves him in steps longer than the arrival radius: he steps over the end back and forth.
	const bool bMayBePlaced = IsValid(UnitMesh) &&
		not GetWasSquadUnitMeshRecentlySeenByAnyPlayer(UnitMesh, UnseenArrivalToleranceSeconds) &&
		not UNavigationSystemV1::NavigationRaycast(
			GetWorld(),
			GetNavAgentLocation(),
			ArrivalLocation,
			NavigationHitLocation,
			M_AISquadUnit->GetDefaultNavigationFilterClass(),
			M_AISquadUnit);
	UE_LOG(LogRTSSquadUnitCover, Verbose, TEXT("Overdue walk of %s; distance_cm=%.0f placed=%d command=%s."),
	       *GetName(), FVector::Dist2D(GetActorLocation(), ArrivalLocation), bMayBePlaced ? 1 : 0,
	       *UEnum::GetValueAsString(M_ActiveCommand));
	if (bMayBePlaced)
	{
		SetActorLocation(
			ArrivalLocation + FVector::UpVector * UnitCapsule->GetScaledCapsuleHalfHeight(),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
	}
}

void ASquadUnit::UpdatePlannedMoveArrival()
{
	constexpr float UnseenToleranceSeconds = 0.5f;
	if (TryLeaveSpotUnderPath())
	{
		return;
	}
	if (M_PlayerPlannedPosition.Type == ESquadPlannedPositionType::None)
	{
		UpdateUnplannedWalkArrival();
		return;
	}
	const FVector ArrivalLocation = GetArrivalLocationForPlannedPosition(M_PlayerPlannedPosition);
	const bool bIsWalkingPlannedMove = M_ActiveCommand == EAbilityID::IdMove && GetIsPathFollowingActive();
	if (not GetIsWalkOverdueNearGoal(bIsWalkingPlannedMove, ArrivalLocation))
	{
		return;
	}
	const USkeletalMeshComponent* UnitMesh = GetMesh();
	if (IsValid(UnitMesh) && not GetWasSquadUnitMeshRecentlySeenByAnyPlayer(UnitMesh, UnseenToleranceSeconds))
	{
		PlaceUnseenUnitOnPlannedPosition(ArrivalLocation);
		CompletePlannedMoveInPlace();
		return;
	}
	if (M_PlannedMoveWatch.bHasRestartedFromStandstill)
	{
		CompletePlannedMoveInPlace();
		return;
	}
	// From a standstill the unit heads straight for its spot instead of swinging around it. Stopping the path
	// alone keeps the running speed, and with it the circle the unit is stuck on.
	M_PlannedMoveWatch.bHasRestartedFromStandstill = true;
	UCharacterMovementComponent* MovementToHalt = GetCharacterMovement();
	if (IsValid(MovementToHalt) && GetIsValidAISquadUnit())
	{
		// Halting also aborts the path; unbound first so that abort is not taken for the end of the command.
		M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
		MovementToHalt->StopMovementImmediately();
	}
	if (StartPlannedMoveRequest(ArrivalLocation) != ESquadPlannedMoveStart::Walking)
	{
		CompletePlannedMoveInPlace();
	}
}

void ASquadUnit::ExecutePlannedMove(const FSquadUnitPlannedPosition& PlannedPosition)
{
	CancelAutomaticCoverForCommandMovement(TEXT("ExecutePlannedMove"));
	M_ActiveCommand = EAbilityID::IdMove;
	M_MoveReport.BeginMove();
	M_UnstartedMove.Begin(GetArrivalLocationForPlannedPosition(PlannedPosition), GetActorLocation());
	SetPlayerPlannedPosition(PlannedPosition);
	if (bM_IsInParachuteDrop)
	{
		// Kept as his part of the squad's command; EndParachuteDrop sends him off.
		return;
	}
	UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	// Reserved now, so nobody else takes the point while this unit is on its way.
	if (IsValid(CoverSubsystem))
	{
		TryAssignPlannedCoverForWalk(*CoverSubsystem);
	}
	const ESquadPlannedMoveStart StartResult = StartPlannedMoveRequest(
		GetArrivalLocationForPlannedPosition(PlannedPosition));
	if (StartResult == ESquadPlannedMoveStart::Walking || not IsValid(World))
	{
		return;
	}
	// The squad's command must still hear from this unit, but not from inside the call that starts the command:
	// a unit that is already there reports on the first retry, one that could not start keeps trying for a while.
	StartPlannedMoveRetries();
	if (StartResult != ESquadPlannedMoveStart::Failed)
	{
		M_PlannedMoveWatch.StartRetryDeadlineWorldSeconds = World->GetTimeSeconds();
	}
}

void ASquadUnit::StartPlannedMoveRetries()
{
	constexpr float StartRetrySeconds = 1.5f;
	constexpr float StartRetryIntervalSeconds = 0.1f;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	M_PlannedMoveWatch.StartRetryDeadlineWorldSeconds = World->GetTimeSeconds() + StartRetrySeconds;
	World->GetTimerManager().SetTimer(
		M_PlannedMoveStartRetryTimer,
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			RetryPlannedMoveStart();
		}),
		StartRetryIntervalSeconds,
		true);
}

void ASquadUnit::RetryPlannedMoveStart()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const bool bStillWaitingToStart = M_ActiveCommand == EAbilityID::IdMove &&
		M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::None && not GetIsPathFollowingActive();
	if (not bStillWaitingToStart)
	{
		World->GetTimerManager().ClearTimer(M_PlannedMoveStartRetryTimer);
		return;
	}
	if (World->GetTimeSeconds() < M_PlannedMoveWatch.StartRetryDeadlineWorldSeconds)
	{
		const ESquadPlannedMoveStart StartResult = StartPlannedMoveRequest(
			GetArrivalLocationForPlannedPosition(M_PlayerPlannedPosition));
		if (StartResult == ESquadPlannedMoveStart::Failed)
		{
			return;
		}
		if (StartResult == ESquadPlannedMoveStart::Walking)
		{
			World->GetTimerManager().ClearTimer(M_PlannedMoveStartRetryTimer);
			return;
		}
	}
	World->GetTimerManager().ClearTimer(M_PlannedMoveStartRetryTimer);
	if (TryStartPlannedMoveNearMates())
	{
		return;
	}
	CompletePlannedMoveInPlace();
}

ESquadPlannedMoveStart ASquadUnit::StartPlannedMoveRequest(const FVector& ArrivalLocation)
{
	if (not GetIsValidAISquadUnit())
	{
		return ESquadPlannedMoveStart::Failed;
	}
	// Unbound while stopping so aborting the previous movement is not reported as the end of this command.
	M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
	M_AISquadUnit->StopMovement();
	FAIMoveRequest MoveRequest(ArrivalLocation);
	FRTSNavigationHelpers::ConfigureMoveRequestForPartialPathFinding(MoveRequest);
	MoveRequest.SetAcceptanceRadius(DeveloperSettings::GamePlay::Navigation::SquadUnitAcceptanceRadius);
	MoveRequest.SetReachTestIncludesAgentRadius(true);
	MoveRequest.SetCanStrafe(false);
	MoveRequest.SetNavigationFilter(M_AISquadUnit->GetDefaultNavigationFilterClass());
	const EPathFollowingRequestResult::Type MoveResult = M_AISquadUnit->MoveTo(MoveRequest);
	if (MoveResult == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		return ESquadPlannedMoveStart::AlreadyThere;
	}
	if (MoveResult != EPathFollowingRequestResult::RequestSuccessful &&
		not StartPlannedMoveFromNearestNavigableLocation(MoveRequest))
	{
		const UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("Planned move of %s could not start; distance_cm=%.0f root_motion=%d."),
			*GetName(),
			FVector::Dist2D(GetActorLocation(), ArrivalLocation),
			IsValid(UnitMovement) && UnitMovement->HasAnimRootMotion() ? 1 : 0);
		return ESquadPlannedMoveStart::Failed;
	}
	M_PlannedMoveRequestID = M_AISquadUnit->GetCurrentMoveRequestID();
	M_AISquadUnit->ReceiveMoveCompleted.AddDynamic(this, &ASquadUnit::OnMoveCompleted);
	const UPathFollowingComponent* const Following = M_AISquadUnit->GetPathFollowingComponent();
	const FNavPathSharedPtr Path = IsValid(Following) ? Following->GetPath() : nullptr;
	UE_LOG(LogRTSSquadUnitCover, Verbose, TEXT("Planned move of %s from %s to %s; path_points=%d partial=%d ends=%s."), *GetName(),
	       *GetActorLocation().ToCompactString(), *ArrivalLocation.ToCompactString(), Path.IsValid() ? Path->GetPathPoints().Num() : 0,
	       Path.IsValid() && Path->IsPartial() ? 1 : 0, Path.IsValid() ? *Path->GetEndLocation().ToCompactString() : TEXT("none"));
	return ESquadPlannedMoveStart::Walking;
}

bool ASquadUnit::StartPlannedMoveFromNearestNavigableLocation(const FAIMoveRequest& MoveRequest)
{
	const FVector NavigableSearchExtent(200.0f, 200.0f, 250.0f);
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(NavigationSystem))
	{
		return false;
	}
	FNavLocation NavigableStart;
	// The soldier's own navmesh: the default one may belong to vehicles.
	const ANavigationData* UnitNavigationData = NavigationSystem->GetNavDataForProps(
		GetNavAgentPropertiesRef(),
		GetActorLocation());
	if (UnitNavigationData == nullptr)
	{
		return false;
	}
	// Projected with the filter the path will use: next to its cover a soldier can stand on navmesh that exists
	// but that infantry paths may not start from.
	const FSharedConstNavQueryFilter UnitQueryFilter = UNavigationQueryFilter::GetQueryFilter(
		*UnitNavigationData,
		M_AISquadUnit,
		MoveRequest.GetNavigationFilter());
	if (not NavigationSystem->ProjectPointToNavigation(
		GetActorLocation(),
		NavigableStart,
		NavigableSearchExtent,
		UnitNavigationData,
		UnitQueryFilter))
	{
		return false;
	}
	FPathFindingQuery PathQuery;
	if (not M_AISquadUnit->BuildPathfindingQuery(MoveRequest, NavigableStart.Location, PathQuery))
	{
		return false;
	}
	FNavPathSharedPtr PathFromNavigableStart;
	M_AISquadUnit->FindPathForMoveRequest(MoveRequest, PathQuery, PathFromNavigableStart);
	if (not PathFromNavigableStart.IsValid())
	{
		return false;
	}
	return M_AISquadUnit->RequestMove(MoveRequest, PathFromNavigableStart).IsValid();
}

void ASquadUnit::CompletePlannedMoveInPlace()
{
	UE_LOG(
		LogRTSSquadUnitCover,
		Verbose,
		TEXT("Planned move of %s completed in place; distance_cm=%.0f restarted=%d."),
		*GetName(),
		FVector::Dist2D(GetActorLocation(), GetArrivalLocationForPlannedPosition(M_PlayerPlannedPosition)),
		M_PlannedMoveWatch.bHasRestartedFromStandstill ? 1 : 0);
	if (GetIsValidAISquadUnit())
	{
		M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
		M_AISquadUnit->StopMovement();
	}
	ApplyPlayerPlannedFacing();
	// Before the report: the last unit's report ends the squad's command, and that would still find this unit
	// on its way to cover instead of in it.
	EnterPlannedCoverAfterWalk();
	OnCommandComplete();
}

bool ASquadUnit::TryAssignPlannedCoverForWalk(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	constexpr float RefusedPointRetrySeconds = 1.0f;
	const bool bWalksToPlannedCover = M_ActiveCommand == EAbilityID::IdMove && M_PlayerPlannedPosition.GetIsCover() &&
		not M_CoverRuntimeState.GetHasAssignment() && not GetIsCoverSearchOnCooldown();
	if (not bWalksToPlannedCover || not GetIsSquadEligibleForAutomaticCover())
	{
		return false;
	}
	// A waypoint the squad only passes through is no place to settle into cover.
	const UCommandData* SquadCommandData = IsValid(M_SquadController) ? M_SquadController->GetIsValidCommandData() : nullptr;
	if (IsValid(SquadCommandData) && SquadCommandData->GetHasQueuedMovementCommandAfterActive())
	{
		return false;
	}
	FRTSCoverPoint PlannedCoverPoint;
	if (not CoverSubsystem.TryReserveCoverPointById(*this, M_PlayerPlannedPosition.CoverPoint.PointId, PlannedCoverPoint))
	{
		// Often still held by the squad mate that is about to leave it under the same order.
		DelayNextCoverSearch(RefusedPointRetrySeconds);
		return false;
	}
	if (not SetCoverAssignment(PlannedCoverPoint, ESquadUnitCoverUseReason::AfterMoveCommand))
	{
		CoverSubsystem.ReleaseCoverReservation(*this, PlannedCoverPoint.PointId);
		return false;
	}
	SetCoverState(ESquadUnitCoverState::MovingToCover);
	M_CoverMoveGuard.bWalkBelongsToMoveCommand = true;
	PlanCoverApproachMove();
	return true;
}

void ASquadUnit::EnterPlannedCoverAfterWalk()
{
	if (not M_CoverMoveGuard.bWalkBelongsToMoveCommand)
	{
		return;
	}
	M_CoverMoveGuard.bWalkBelongsToMoveCommand = false;
	if (M_CoverRuntimeState.State != ESquadUnitCoverState::MovingToCover)
	{
		return;
	}
	const float DistanceToEntry = FVector::Dist2D(GetActorLocation(), GetCoverEntryLocation());
	if (DistanceToEntry <= SquadUnitCoverMoveStatics::MaximumOccupancyDistance && GetIsOnFloorOf(GetCoverEntryLocation()))
	{
		EnterAssignedCover();
		return;
	}
	// The order's walk stopped short, for example on a partial path: the cover walk covers the rest.
	if (not StartCoverMovement())
	{
		ClearCoverStateInternal(false);
	}
}

FVector ASquadUnit::GetArrivalLocationForPlannedPosition(const FSquadUnitPlannedPosition& PlannedPosition) const
{
	return PlannedPosition.GetIsCover()
		? GetCoverEntryLocationForPoint(PlannedPosition.CoverPoint)
		: PlannedPosition.Location;
}

bool ASquadUnit::TryUsePlayerPlannedPosition(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	constexpr float PlannedPositionRecheckSeconds = 2.0f;
	if (M_PlayerPlannedPosition.Type == ESquadPlannedPositionType::None)
	{
		return false;
	}
	// The player put this soldier in the open on purpose; it stays there until it has something to shoot at.
	if (M_PlayerPlannedPosition.Type == ESquadPlannedPositionType::RegularStanding)
	{
		DelayNextCoverSearch(PlannedPositionRecheckSeconds);
		return true;
	}
	FRTSCoverPoint PlannedCoverPoint;
	if (not CoverSubsystem.TryReserveCoverPointById(
		*this,
		M_PlayerPlannedPosition.CoverPoint.PointId,
		PlannedCoverPoint))
	{
		// The previewed point is gone or taken; fall back to the normal search from here on.
		M_PlayerPlannedPosition = FSquadUnitPlannedPosition();
		return false;
	}
	if (not SetCoverAssignment(PlannedCoverPoint, ESquadUnitCoverUseReason::AfterMoveCommand))
	{
		CoverSubsystem.ReleaseCoverReservation(*this, PlannedCoverPoint.PointId);
		return true;
	}
	if (not StartCoverMovement())
	{
		ClearCoverStateInternal(false);
	}
	return true;
}

void ASquadUnit::ApplyPlayerPlannedFacing()
{
	if (M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::RegularStanding)
	{
		return;
	}
	const FVector PlannedFacing = M_PlayerPlannedPosition.Facing.GetSafeNormal2D();
	if (not PlannedFacing.IsNearlyZero())
	{
		SetActorRotation(PlannedFacing.Rotation());
	}
}

FVector ASquadUnit::GetCoverEntryLocationForPoint(const FRTSCoverPoint& CoverPoint) const
{
	// Silent: without an animation instance there is no enter clip whose travel needs room.
	if (not IsValid(AnimBp_SquadUnit))
	{
		return CoverPoint.Location;
	}
	const FSquadUnitCoverLocalOffset EnterStartOffset = AnimBp_SquadUnit->GetCoverEnterStartOffset(
		SquadUnitCoverMoveStatics::GetCoverAnimationPose(CoverPoint.CoverType));
	const FVector ClipStart = CoverPoint.Location + GetCoverLocalOffsetInWorld(CoverPoint, EnterStartOffset);
	return GetHasRoomForCoverEnterClip(CoverPoint, ClipStart) ? ClipStart : CoverPoint.Location;
}

FVector ASquadUnit::GetStandingCoverExposedWorldOffset(
	const FRTSCoverPoint& CoverPoint,
	const FVector& DefaultWorldOffset) const
{
	if (RTSCoverTypes::GetFiresFromProtectedPose(CoverPoint.CoverType))
	{
		return FVector::ZeroVector;
	}
	FSquadUnitCoverLocalOffset ExposedOffset;
	const bool bHasAuthoredExposure = IsValid(AnimBp_SquadUnit) &&
		AnimBp_SquadUnit->TryGetStandingCoverExposedOffset(
			SquadUnitCoverMoveStatics::GetCoverAnimationPose(CoverPoint.CoverType),
			ExposedOffset);
	return bHasAuthoredExposure ? GetCoverLocalOffsetInWorld(CoverPoint, ExposedOffset) : DefaultWorldOffset;
}

FVector ASquadUnit::GetCoverExposedLocation() const
{
	const FRTSCoverPoint& CoverPoint = M_CoverRuntimeState.AssignedCoverPoint;
	const UWorld* World = GetWorld();
	const URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	const FVector DefaultWorldOffset = IsValid(CoverSubsystem)
		? CoverSubsystem->GetStandingPeekOffset(CoverPoint)
		: FVector::ZeroVector;
	return CoverPoint.GetHoldLocation() + GetStandingCoverExposedWorldOffset(CoverPoint, DefaultWorldOffset);
}

bool ASquadUnit::TryGetSettledCoverCapsuleError(float& OutErrorCentimeters) const
{
	OutErrorCentimeters = 0.0f;
	if (not M_CoverRuntimeState.GetIsOccupyingCover() || M_CoverCapsuleSlide.bIsActive)
	{
		return false;
	}
	const bool bIsExposed = M_CoverRuntimeState.State == ESquadUnitCoverState::Exposed;
	const ESquadCoverAnimAction SettledAction = bIsExposed
		? ESquadCoverAnimAction::Exposed
		: ESquadCoverAnimAction::Protected;
	if (IsValid(AnimBp_SquadUnit) && AnimBp_SquadUnit->GetCoverAnimAction() != SettledAction)
	{
		return false;
	}
	if (M_EmplacementOperation.bHasOperatorPlace)
	{
		// At his emplacement's gun, which is where he belongs.
		return true;
	}
	const FVector ExpectedLocation = bIsExposed
		? GetCoverExposedLocation()
		: M_CoverRuntimeState.AssignedCoverPoint.GetHoldLocation();
	OutErrorCentimeters = FVector::Dist2D(GetActorLocation(), ExpectedLocation);
	return true;
}

void ASquadUnit::AlignCapsuleToCoverLocation(const FVector& TargetLocation, const float SlideSeconds)
{
	StopCoverCapsuleSlide();
	// A unit on a cover socket is placed by its feet, height included; any other only across the ground.
	const UCapsuleComponent* UnitCapsule = GetCapsuleComponent();
	const FVector FeetLocation = GetActorLocation() - FVector::UpVector *
		(IsValid(UnitCapsule) ? UnitCapsule->GetScaledCapsuleHalfHeight() : 0.0f);
	const float DistanceToTarget = M_CoverMoveGuard.bIsSnappedToCoverSocket
		? FVector::Dist(FeetLocation, TargetLocation)
		: FVector::Dist2D(FeetLocation, TargetLocation);
	UWorld* World = GetWorld();
	const bool bPlaceImmediately = SlideSeconds <= 0.0f || not IsValid(World) ||
		DistanceToTarget <= SquadUnitCoverMoveStatics::CapsuleAlignmentTolerance;
	if (bPlaceImmediately)
	{
		PlaceCapsuleAtCoverLocation(TargetLocation);
		return;
	}
	M_CoverCapsuleSlide.StartLocation = FeetLocation;
	M_CoverCapsuleSlide.TargetLocation = TargetLocation;
	M_CoverCapsuleSlide.DurationSeconds = SlideSeconds;
	M_CoverCapsuleSlide.ElapsedSeconds = 0.0f;
	M_CoverCapsuleSlide.bIsActive = true;
	World->GetTimerManager().SetTimer(
		M_CoverCapsuleSlide.TimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			TickCoverCapsuleSlide();
		}),
		SquadUnitCoverMoveStatics::CapsuleSlideTickSeconds,
		true);
}

void ASquadUnit::TickCoverCapsuleSlide()
{
	if (not M_CoverCapsuleSlide.bIsActive)
	{
		return;
	}
	M_CoverCapsuleSlide.ElapsedSeconds += SquadUnitCoverMoveStatics::CapsuleSlideTickSeconds;
	const float SlideAlpha = FMath::Clamp(
		M_CoverCapsuleSlide.ElapsedSeconds / M_CoverCapsuleSlide.DurationSeconds,
		0.0f,
		1.0f);
	PlaceCapsuleAtCoverLocation(FMath::Lerp(
		M_CoverCapsuleSlide.StartLocation,
		M_CoverCapsuleSlide.TargetLocation,
		FMath::SmoothStep(0.0f, 1.0f, SlideAlpha)));
	if (SlideAlpha < 1.0f)
	{
		return;
	}
	StopCoverCapsuleSlide();
	if (M_CoverRuntimeState.State == ESquadUnitCoverState::EnteringCover)
	{
		UpdateEnteringCover();
	}
}

void ASquadUnit::FinishCoverCapsuleSlide()
{
	if (not M_CoverCapsuleSlide.bIsActive)
	{
		return;
	}
	// A root-motion clip is about to move the capsule; it must start from the location the slide was heading for.
	PlaceCapsuleAtCoverLocation(M_CoverCapsuleSlide.TargetLocation);
	StopCoverCapsuleSlide();
}

void ASquadUnit::StopCoverCapsuleSlide()
{
	M_CoverCapsuleSlide.bIsActive = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CoverCapsuleSlide.TimerHandle);
	}
}

void ASquadUnit::PlaceCapsuleAtCoverLocation(const FVector& TargetLocation)
{
	const UCapsuleComponent* UnitCapsule = GetCapsuleComponent();
	if (M_CoverMoveGuard.bIsSnappedToCoverSocket && IsValid(UnitCapsule))
	{
		// An emplacement keeps its soldier at its gun, whichever pose the cover logic puts him in.
		const FVector FeetLocation = M_EmplacementOperation.bHasOperatorPlace
			? M_EmplacementOperation.OperatorFeetLocation
			: TargetLocation;
		// Movement is off, so the capsule stays exactly here, whatever floor lies above or below.
		SetActorLocation(
			FeetLocation + FVector::UpVector * UnitCapsule->GetScaledCapsuleHalfHeight(),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
		return;
	}
	// Cover locations are navmesh points at ground level; the capsule keeps its own height and re-finds the floor.
	const FVector CapsuleLocation(TargetLocation.X, TargetLocation.Y, GetActorLocation().Z);
	SetActorLocation(CapsuleLocation, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* UnitMovement = GetCharacterMovement())
	{
		UnitMovement->bForceNextFloorCheck = true;
	}
}

bool ASquadUnit::GetHasCoverStepTimedOut() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) && World->GetTimeSeconds() > M_CoverMoveGuard.StepDeadlineWorldSeconds;
}

void ASquadUnit::StartCoverStepDeadline(const float DurationSeconds)
{
	const UWorld* World = GetWorld();
	M_CoverMoveGuard.StepDeadlineWorldSeconds = IsValid(World) ? World->GetTimeSeconds() + DurationSeconds : 0.0f;
}

bool ASquadUnit::GetIsCoverUsableAgainstTarget(
	URTSCoverFinderWorldSubsystem& CoverSubsystem,
	AActor& TargetActor,
	const FVector& TargetLocation,
	const bool bTargetIsAttackOrder,
	bool& OutShouldLeaveCover)
{
	// While waiting hidden the lane is not traced on every update; twice a second notices a change soon enough.
	constexpr float InvalidTargetRecheckSeconds = 0.5f;
	OutShouldLeaveCover = false;
	const UWorld* World = GetWorld();
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	const float WorldSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.0f;
	const bool bIsWaitingHidden = M_CoverMoveGuard.InvalidTargetSinceWorldSeconds >= 0.0f;
	const bool bIsHoldingTrench = GetIsHoldingTrenchCover();
	// An attack order is tested at once: its target must never be waited out. A soldier in a trench waits it out
	// all the same, since he stays whatever the test says.
	if (bIsWaitingHidden && (not bTargetIsAttackOrder || bIsHoldingTrench) &&
		WorldSeconds < M_CoverMoveGuard.NextInvalidTargetRecheckWorldSeconds)
	{
		return false;
	}
	if (not bIsWaitingHidden && not GetShouldRevalidateCoverLane(TargetActor, TargetLocation))
	{
		return true;
	}
	if (CoverSubsystem.GetIsCoverPointValidAgainstTarget(
		*this,
		M_CoverRuntimeState.AssignedCoverPoint,
		TargetActor,
		TargetLocation))
	{
		if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
		{
			if (bIsWaitingHidden)
			{
				UE_LOG(
					LogRTSSquadUnitCover,
					Verbose,
					TEXT("RTS_COVER_WAIT_ENDED unit=%s kept_cover=1 waited_seconds=%.1f target=%s"),
					*GetName(),
					WorldSeconds - M_CoverMoveGuard.InvalidTargetSinceWorldSeconds,
					*TargetActor.GetName());
			}
		}
		M_CoverMoveGuard.InvalidTargetSinceWorldSeconds = -1.0f;
		RecordValidatedCoverTarget(&TargetActor, TargetLocation);
		return true;
	}
	M_CoverValidatedTarget.Reset();
	if (not bIsWaitingHidden)
	{
		M_CoverMoveGuard.InvalidTargetSinceWorldSeconds = WorldSeconds;
	}
	M_CoverMoveGuard.NextInvalidTargetRecheckWorldSeconds = WorldSeconds + InvalidTargetRecheckSeconds;
	const ERTSCoverInvalidTargetDecision Decision = FRTSCombatCoverScoring::DecideOnInvalidTarget(
		bTargetIsAttackOrder,
		WorldSeconds - M_CoverMoveGuard.InvalidTargetSinceWorldSeconds,
		IsValid(CoverSettings) ? CoverSettings->M_CoverTargetChangeToleranceSeconds : 0.0f);
	// A target out of range is not judged here (see GetCoverJudgementTarget); that one makes the squad walk, and
	// the walk cancels cover. One that is in range but blocked or off to the side is waited out in the trench.
	OutShouldLeaveCover = Decision == ERTSCoverInvalidTargetDecision::LeaveCover && not bIsHoldingTrench;
	if (OutShouldLeaveCover)
	{
		M_CoverMoveGuard.InvalidTargetSinceWorldSeconds = -1.0f;
	}
	return false;
}

void ASquadUnit::SetOperatedEmplacement(AActor* Emplacement)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	AActor* PreviousEmplacement = M_EmplacementOperation.Emplacement.Get();
	if (PreviousEmplacement == Emplacement)
	{
		return;
	}
	M_EmplacementOperation.Emplacement = Emplacement;
	M_EmplacementOperation.bWantsOperatorStanding = false;
	M_EmplacementOperation.bHasOperatorPlace = false;
	// Silent: a soldier whose weapon is gone crews the emplacement all the same.
	if (not IsValid(M_InfantryWeapon))
	{
		return;
	}
	// The emplacement is a fire restriction of its own, so the cover updates cannot release the rifle by accident.
	if (IsValid(PreviousEmplacement))
	{
		M_InfantryWeapon->SetCoverFireBlocked(PreviousEmplacement, false);
	}
	if (IsValid(Emplacement))
	{
		M_InfantryWeapon->SetCoverFireBlocked(Emplacement, true);
	}
	// His hands are on the emplacement's gun.
	M_InfantryWeapon->SetActorHiddenInGame(IsValid(Emplacement));
	// Off the gun while his squad still attacks ground: his own weapon takes the order the gun had.
	FVector OrderedGround = FVector::ZeroVector;
	if (not IsValid(Emplacement) && GetActiveAttackGroundLocation(OrderedGround))
	{
		M_InfantryWeapon->SetEngageGroundLocation(OrderedGround);
	}
}

bool ASquadUnit::TryMoveToCoverPoint(const int64 PointId)
{
	UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	if (not IsValid(CoverSubsystem) || not IsUnitAlive() || GetIsSuppressed() ||
		not GetIsSquadEligibleForAutomaticCover())
	{
		return false;
	}
	FRTSCoverPoint CoverPoint;
	if (not CoverSubsystem->TryReserveCoverPointById(*this, PointId, CoverPoint))
	{
		return false;
	}
	// Taking the new point gives up the one he holds and puts him back beside its socket.
	if (not SetCoverAssignment(CoverPoint, ESquadUnitCoverUseReason::AfterMoveCommand))
	{
		CoverSubsystem->ReleaseCoverReservation(*this, CoverPoint.PointId);
		return false;
	}
	if (not StartCoverMovement())
	{
		ClearCoverStateInternal(false);
		return false;
	}
	return true;
}

void ASquadUnit::SetEmplacementWantsOperatorStanding(const bool bWantsOperatorStanding)
{
	M_EmplacementOperation.bWantsOperatorStanding = bWantsOperatorStanding;
	if (not bWantsOperatorStanding && M_CoverRuntimeState.State == ESquadUnitCoverState::Exposed)
	{
		ReturnToProtectedCover(TEXT("emplacement operator ducked"));
	}
}

bool ASquadUnit::GetIsHoldingCoverSocketAt(const FVector& SocketLocation) const
{
	constexpr float SameSocketToleranceCm = 2.0f;
	// The engine's alive check is not const.
	return M_CoverMoveGuard.bIsSnappedToCoverSocket && const_cast<ASquadUnit*>(this)->IsUnitAlive() &&
		M_CoverRuntimeState.AssignedCoverPoint.SnapLocation.Equals(SocketLocation, SameSocketToleranceCm);
}

void ASquadUnit::SetEmplacementOperatorPlace(const FVector& FeetLocation, const float Yaw)
{
	const UCapsuleComponent* UnitCapsule = GetCapsuleComponent();
	if (not GetIsOperatingEmplacement() || not M_CoverMoveGuard.bIsSnappedToCoverSocket || not IsValid(UnitCapsule))
	{
		return;
	}
	M_EmplacementOperation.bHasOperatorPlace = true;
	M_EmplacementOperation.OperatorFeetLocation = FeetLocation;
	SetActorLocationAndRotation(
		FeetLocation + FVector::UpVector * UnitCapsule->GetScaledCapsuleHalfHeight(),
		FRotator(0.0f, Yaw, 0.0f),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
}

void ASquadUnit::UpdateProtectedCoverAtEmplacement()
{
	M_CoverValidatedTarget.Reset();
	SetCoverWeaponFireBlocked(true);
	if (not M_EmplacementOperation.bWantsOperatorStanding)
	{
		return;
	}
	// The gun already has its target: no pause between two step-outs holds its crew down.
	M_CoverMoveGuard.EarliestExposeWorldSeconds = 0.0f;
	ExposeFromStandingCover();
}

void ASquadUnit::UpdateExposedCoverAtEmplacement()
{
	SetCoverWeaponFireBlocked(true);
	if (M_EmplacementOperation.bWantsOperatorStanding)
	{
		return;
	}
	ReturnToProtectedCover(TEXT("emplacement has nothing to shoot at"));
}

void ASquadUnit::UpdateProtectedCover(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	if (GetIsOperatingEmplacement())
	{
		UpdateProtectedCoverAtEmplacement();
		return;
	}
	FVector TargetLocation = FVector::ZeroVector;
	bool bTargetIsAttackOrder = false;
	AActor* TargetActor = GetCoverJudgementTarget(TargetLocation, bTargetIsAttackOrder);
	if (not IsValid(TargetActor))
	{
		M_CoverValidatedTarget.Reset();
		M_CoverMoveGuard.InvalidTargetSinceWorldSeconds = -1.0f;
		SetCoverWeaponFireBlocked(true);
		return;
	}
	bool bShouldLeaveCover = false;
	if (not GetIsCoverUsableAgainstTarget(
		CoverSubsystem,
		*TargetActor,
		TargetLocation,
		bTargetIsAttackOrder,
		bShouldLeaveCover))
	{
		// Either on its way out, or hidden until the target can be engaged from here again.
		SetCoverWeaponFireBlocked(true);
		if (bShouldLeaveCover)
		{
			LeaveCoverUnusableAgainstTarget(bTargetIsAttackOrder
				? TEXT("protected point cannot engage the attack order's target")
				: TEXT("protected point stayed unusable against the target"));
		}
		return;
	}
	if (TryRepositionToBetterCombatCover(CoverSubsystem, *TargetActor, TargetLocation))
	{
		return;
	}

	if (RTSCoverTypes::GetFiresFromProtectedPose(M_CoverRuntimeState.AssignedCoverPoint.CoverType))
	{
		SetCoverWeaponFireBlocked(false);
		return;
	}
	if (bTargetIsAttackOrder)
	{
		// The player's attack order is never held back by the pause between two step-outs.
		M_CoverMoveGuard.EarliestExposeWorldSeconds = 0.0f;
	}
	ExposeFromStandingCover();
}

void ASquadUnit::OnWeaponReloadStarted(const float ReloadTime)
{
	const UWorld* World = GetWorld();
	M_CoverMoveGuard.ReloadEndWorldSeconds = IsValid(World) ? World->GetTimeSeconds() + ReloadTime : 0.0f;
	// The reload clip needs the whole body; the spraying picks up again when the weapon is loaded.
	if (GetIsStressed() && IsValid(AnimBp_SquadUnit))
	{
		AnimBp_SquadUnit->SetCoverSpray(ESquadCoverSprayStance::None);
	}
	// Crouch cover is ducked into by the reload clip itself; a unit that stepped out or stood up goes back first.
	if (M_CoverRuntimeState.State == ESquadUnitCoverState::Exposed)
	{
		ReturnToProtectedCover(TEXT("reload"));
	}
	// Silent: a unit whose animation instance is not set up yet simply shows no reload.
	if (IsValid(AnimBp_SquadUnit))
	{
		AnimBp_SquadUnit->PlayReloadAnim(ReloadTime);
	}
}

FVector ASquadUnit::GetPathStartLocation() const
{
	return M_CoverMoveGuard.bIsSnappedToCoverSocket
		? M_CoverRuntimeState.AssignedCoverPoint.Location
		: GetActorLocation();
}

bool ASquadUnit::GetIsReloadingInCover() const
{
	const UWorld* World = GetWorld();
	return M_CoverRuntimeState.GetIsOccupyingCover() && IsValid(World) &&
		World->GetTimeSeconds() < M_CoverMoveGuard.ReloadEndWorldSeconds;
}

void ASquadUnit::ExposeFromStandingCover()
{
	SetCoverWeaponFireBlocked(true);
	// Stays down until the weapon is loaded again.
	if (GetIsReloadingInCover())
	{
		return;
	}
	const UWorld* World = GetWorld();
	if (IsValid(World) && World->GetTimeSeconds() < M_CoverMoveGuard.EarliestExposeWorldSeconds)
	{
		return;
	}
	if (not GetIsValidAnimBpSquadUnit())
	{
		PlaceCapsuleAtCoverLocation(GetCoverExposedLocation());
		SetCoverState(ESquadUnitCoverState::Exposed);
		SetCoverWeaponFireBlocked(false);
		return;
	}
	if (AnimBp_SquadUnit->GetCoverAnimAction() != ESquadCoverAnimAction::Protected)
	{
		return;
	}
	// OnCoverAnimReachedExposed lines the capsule up and releases the weapon once the pose is reached.
	FinishCoverCapsuleSlide();
	if (AnimBp_SquadUnit->StartStandingCoverPeek())
	{
		StartCoverTransitionDeadline();
	}
}

void ASquadUnit::UpdateExposedCover(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	// A unit that is already stepping back must finish that before it may fire or expose again.
	if (GetIsValidAnimBpSquadUnit() &&
		AnimBp_SquadUnit->GetCoverAnimAction() != ESquadCoverAnimAction::Exposed)
	{
		SetCoverWeaponFireBlocked(true);
		return;
	}
	if (GetIsOperatingEmplacement())
	{
		UpdateExposedCoverAtEmplacement();
		return;
	}

	FVector TargetLocation = FVector::ZeroVector;
	bool bTargetIsAttackOrder = false;
	AActor* TargetActor = GetCoverJudgementTarget(TargetLocation, bTargetIsAttackOrder);
	if (not IsValid(TargetActor))
	{
		HoldExposedCoverWithoutUsableTarget(TEXT("weapon had no target in range for the hold time"));
		return;
	}
	bool bShouldLeaveCover = false;
	if (not GetIsCoverUsableAgainstTarget(
		CoverSubsystem,
		*TargetActor,
		TargetLocation,
		bTargetIsAttackOrder,
		bShouldLeaveCover))
	{
		if (bShouldLeaveCover)
		{
			LeaveCoverUnusableAgainstTarget(bTargetIsAttackOrder
				? TEXT("exposed point cannot engage the attack order's target")
				: TEXT("exposed point stayed unusable against the target"));
			return;
		}
		// Once the hold time is over it steps back behind the cover and waits there; the protected update
		// decides what happens next.
		HoldExposedCoverWithoutUsableTarget(TEXT("target could not be engaged from this point for the hold time"));
		return;
	}
	M_CoverMoveGuard.ExposedWithoutTargetSinceWorldSeconds = -1.0f;
	if (TryRepositionToBetterCombatCover(CoverSubsystem, *TargetActor, TargetLocation))
	{
		return;
	}
	RecordValidatedCoverTarget(TargetActor, TargetLocation);
	SetCoverWeaponFireBlocked(false);
}

void ASquadUnit::HoldExposedCoverWithoutUsableTarget(const TCHAR* StepBackReason)
{
	// The next target has to be tested from this position before the weapon may fire at it.
	M_CoverValidatedTarget.Reset();
	SetCoverWeaponFireBlocked(true);
	const UWorld* World = GetWorld();
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	if (not IsValid(World) || not IsValid(CoverSettings))
	{
		ReturnToProtectedCover(StepBackReason);
		return;
	}
	const float WorldSeconds = World->GetTimeSeconds();
	if (M_CoverMoveGuard.ExposedWithoutTargetSinceWorldSeconds < 0.0f)
	{
		M_CoverMoveGuard.ExposedWithoutTargetSinceWorldSeconds = WorldSeconds;
	}
	const float SecondsWithoutTarget = WorldSeconds - M_CoverMoveGuard.ExposedWithoutTargetSinceWorldSeconds;
	if (SecondsWithoutTarget < CoverSettings->M_StandingCoverTargetLossHoldSeconds)
	{
		return;
	}
	M_CoverMoveGuard.ExposedWithoutTargetSinceWorldSeconds = -1.0f;
	ReturnToProtectedCover(StepBackReason);
}

void ASquadUnit::ReturnToProtectedCover(const TCHAR* Reason)
{
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("RTS_COVER_RETURN unit=%s type=%s reason=%s"),
			*GetName(),
			*UEnum::GetValueAsString(M_CoverRuntimeState.AssignedCoverPoint.CoverType),
			Reason);
	}
	SetCoverWeaponFireBlocked(true);
	M_CoverValidatedTarget.Reset();
	if (not GetIsValidAnimBpSquadUnit())
	{
		PlaceCapsuleAtCoverLocation(M_CoverRuntimeState.AssignedCoverPoint.GetHoldLocation());
		SetCoverState(ESquadUnitCoverState::Protected);
		return;
	}
	if (AnimBp_SquadUnit->GetCoverAnimAction() != ESquadCoverAnimAction::Exposed)
	{
		return;
	}
	// OnCoverAnimReachedProtected puts the capsule back on the point when the pose is reached.
	FinishCoverCapsuleSlide();
	if (AnimBp_SquadUnit->ReturnToStandingCover())
	{
		StartCoverTransitionDeadline();
	}
}

void ASquadUnit::ClearCoverStateInternal(const bool bStopCoverMovement)
{
	// The unit is leaving its point, so an unfinished alignment is dropped where it is.
	StopCoverCapsuleSlide();
	StopCoverApproachMove();
	// An approach move that stood in for a move order's walk is gone with the cover; the order still has to
	// hear from this unit, or its squad would wait for it forever.
	const bool bOwesMoveCommandCompletion = M_CoverApproachMove.bReplacedMoveCommandWalk && IsUnitAlive();
	M_CoverApproachMove.bReplacedMoveCommandWalk = false;
	M_CoverMoveGuard.bWalkBelongsToMoveCommand = false;
	if (not M_CoverRuntimeState.GetHasAssignment())
	{
		M_CoverMoveRequestID = FAIRequestID::InvalidRequest;
		StopIgnoringCoverObstaclesWithWeapon();
		M_CoverValidatedTarget.Reset();
		M_CoverValidatedTargetLocation = FVector::ZeroVector;
		return;
	}

	constexpr float CoverReacquireDelaySeconds = 0.5f;
	DelayNextCoverSearch(CoverReacquireDelaySeconds);
	const int64 ReservedPointId = M_CoverRuntimeState.AssignedCoverPoint.PointId;
	StopIgnoringCoverObstaclesWithWeapon();
	M_CoverValidatedTarget.Reset();
	M_CoverValidatedTargetLocation = FVector::ZeroVector;
	SetCoverWeaponFireBlocked(false);
	if (GetIsValidAnimBpSquadUnit())
	{
		AnimBp_SquadUnit->CancelCoverAnimation();
	}

	if (bStopCoverMovement && M_CoverMoveRequestID.IsValid() && GetIsValidAISquadUnit())
	{
		M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
		M_CoverMoveRequestID = FAIRequestID::InvalidRequest;
		M_AISquadUnit->StopMovement();
	}
	else
	{
		M_CoverMoveRequestID = FAIRequestID::InvalidRequest;
	}

	if (UWorld* World = GetWorld())
	{
		if (URTSCoverFinderWorldSubsystem* CoverSubsystem = World->GetSubsystem<URTSCoverFinderWorldSubsystem>())
		{
			CoverSubsystem->ReleaseCoverReservation(*this, ReservedPointId);
		}
	}
	ReturnFromCoverSocket();
	M_CoverRuntimeState.Reset();
	if (bOwesMoveCommandCompletion)
	{
		OnCommandComplete();
	}
}

void ASquadUnit::CancelCoverWalkForTerminatedMovement()
{
	// The command is over or replaced: nothing is owed to it any more, whatever carried the unit.
	M_CoverApproachMove.bReplacedMoveCommandWalk = false;
	const bool bIsOnItsWayToCover = M_CoverRuntimeState.State == ESquadUnitCoverState::Assigned ||
		M_CoverRuntimeState.State == ESquadUnitCoverState::MovingToCover;
	// A unit that already took its cover keeps it: this is what lets it settle in before its squad mates
	// arrive. Whatever the squad does next cancels the cover itself when it sets the unit moving.
	if (bIsOnItsWayToCover)
	{
		CancelAutomaticCoverForCommandMovement(TEXT("movement command terminated"));
	}
}

void ASquadUnit::CancelAutomaticCoverForCommandMovement(const TCHAR* MovementSource)
{
	M_CoverApproachMove.bReplacedMoveCommandWalk = false;
	if (not M_CoverRuntimeState.GetHasAssignment())
	{
		return;
	}
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("RTS_COVER_MOVE_CANCEL unit=%s source=%s squad_command=%s"),
			*GetName(),
			MovementSource,
			IsValid(M_SquadController)
				? *UEnum::GetValueAsString(M_SquadController->GetActiveCommandID())
				: TEXT("none"));
	}
	LeaveCoverForReason(TEXT("commanded movement"));
}

void ASquadUnit::LeaveCoverForReason(const TCHAR* Reason)
{
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("RTS_COVER_LEAVE unit=%s state=%s type=%s command=%s reason=%s"),
			*GetName(),
			*UEnum::GetValueAsString(M_CoverRuntimeState.State),
			*UEnum::GetValueAsString(M_CoverRuntimeState.AssignedCoverPoint.CoverType),
			*UEnum::GetValueAsString(M_ActiveCommand),
			Reason);
	}
	ClearCoverStateInternal(true);
}

void ASquadUnit::SetCoverWeaponFireBlocked(const bool bBlocked) const
{
	if (not GetIsValidWeapon())
	{
		return;
	}
	M_InfantryWeapon->SetCoverFireBlocked(const_cast<ASquadUnit*>(this), bBlocked);
}

void ASquadUnit::IgnoreCoverObstaclesWithWeapon(const URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	StopIgnoringCoverObstaclesWithWeapon();
	if (not GetIsValidWeapon())
	{
		return;
	}
	TArray<AActor*> ObstacleActors;
	CoverSubsystem.GatherCoverObstacleActors(M_CoverRuntimeState.AssignedCoverPoint, ObstacleActors);
	for (AActor* ObstacleActor : ObstacleActors)
	{
		if (not IsValid(ObstacleActor) || GetIsCoverObstacleOwnedByEnemy(*ObstacleActor))
		{
			continue;
		}
		M_InfantryWeapon->RegisterCoverIgnoreActor(ObstacleActor, true);
		M_CoverIgnoredObstacleActors.Add(ObstacleActor);
	}
}

void ASquadUnit::StopIgnoringCoverObstaclesWithWeapon()
{
	// Silent: called on every cover clear, also for a unit whose weapon is being swapped out.
	if (IsValid(M_InfantryWeapon))
	{
		for (const TWeakObjectPtr<AActor>& IgnoredObstacleActor : M_CoverIgnoredObstacleActors)
		{
			M_InfantryWeapon->RegisterCoverIgnoreActor(IgnoredObstacleActor.Get(), false);
		}
	}
	M_CoverIgnoredObstacleActors.Reset();
}

bool ASquadUnit::GetWouldShootOwnCover(const URTSCoverFinderWorldSubsystem& CoverSubsystem) const
{
	if (not M_CoverRuntimeState.GetIsOccupyingCover() || not IsValid(M_InfantryWeapon))
	{
		return false;
	}
	const AActor* ProviderActor = CoverSubsystem.ResolveBlockingProvider(M_CoverRuntimeState.AssignedCoverPoint);
	if (not IsValid(ProviderActor) || GetIsCoverObstacleOwnedByEnemy(*ProviderActor))
	{
		return false;
	}
	return not M_InfantryWeapon->GetIsActorIgnoredByWeapon(ProviderActor);
}

void ASquadUnit::ApplyCurrentCoverWeaponState()
{
	if (not M_CoverRuntimeState.GetHasAssignment() || not GetIsValidWeapon())
	{
		return;
	}
	// A weapon that was just swapped in starts with an empty ignore list.
	for (const TWeakObjectPtr<AActor>& IgnoredObstacleActor : M_CoverIgnoredObstacleActors)
	{
		M_InfantryWeapon->RegisterCoverIgnoreActor(IgnoredObstacleActor.Get(), true);
	}
	const bool bCrouchCanFire = M_CoverRuntimeState.State == ESquadUnitCoverState::Protected &&
		RTSCoverTypes::GetFiresFromProtectedPose(M_CoverRuntimeState.AssignedCoverPoint.CoverType);
	const bool bStandingCanFire = M_CoverRuntimeState.State == ESquadUnitCoverState::Exposed;
	const bool bHasValidatedTarget = M_CoverValidatedTarget.Get() != nullptr;
	M_InfantryWeapon->SetCoverFireBlocked(
		this,
		not (bHasValidatedTarget && (bCrouchCanFire || bStandingCanFire)));
}

bool ASquadUnit::GetIsCoverObstacleOwnedByEnemy(const AActor& ObstacleActor) const
{
	constexpr int32 MaximumOwnerDepth = 4;
	// What an RTS component reports until a player has been assigned to it.
	constexpr int32 UnassignedOwningPlayer = 222;
	const AActor* OwnershipActor = &ObstacleActor;
	for (int32 OwnerDepth = 0; OwnerDepth < MaximumOwnerDepth && IsValid(OwnershipActor); ++OwnerDepth)
	{
		const URTSComponent* ObstacleRTSComponent = OwnershipActor->FindComponentByClass<URTSComponent>();
		if (IsValid(ObstacleRTSComponent))
		{
			const int32 ObstacleOwningPlayer = ObstacleRTSComponent->GetOwningPlayer();
			return ObstacleOwningPlayer > 0 && ObstacleOwningPlayer != UnassignedOwningPlayer &&
				ObstacleOwningPlayer != GetOwningPlayer();
		}
		OwnershipActor = OwnershipActor->GetOwner();
	}
	// Rocks, crystals, trees and wrecks belong to nobody.
	return false;
}

AActor* ASquadUnit::GetCurrentCoverTarget(FVector& OutTargetLocation) const
{
	OutTargetLocation = FVector::ZeroVector;
	if (not GetIsValidWeapon())
	{
		return nullptr;
	}
	AActor* TargetActor = M_InfantryWeapon->GetCurrentTargetActor();
	if (not IsValid(TargetActor) || not M_InfantryWeapon->GetIsCurrentTargetInRange())
	{
		return nullptr;
	}
	OutTargetLocation = M_InfantryWeapon->GetCurrentTargetLocation();
	return TargetActor;
}

AActor* ASquadUnit::GetCoverJudgementTarget(FVector& OutTargetLocation, bool& bOutIsAttackOrderTarget) const
{
	bOutIsAttackOrderTarget = false;
	AActor* WeaponTarget = GetCurrentCoverTarget(OutTargetLocation);
	// An attack the aggressive stance started keeps the grace time a weapon target gets.
	const bool bHasAttackOrder = M_ActiveCommand == EAbilityID::IdAttack && IsValid(M_TargetActor) &&
		not bM_IsAttackOrderAutonomous;
	if (not bHasAttackOrder)
	{
		return WeaponTarget;
	}
	if (WeaponTarget == M_TargetActor)
	{
		bOutIsAttackOrderTarget = true;
		return WeaponTarget;
	}
	// The weapon is on another enemy, or on none because this cover blocks the ordered one: the order decides.
	const FVector OrderedTargetLocation = M_TargetActor->GetActorLocation();
	const bool bOrderedTargetInRange = GetIsValidWeapon() &&
		FVector::DistSquared(GetActorLocation(), OrderedTargetLocation) <=
		FMath::Square(M_InfantryWeapon->GetMaxWeaponRange());
	if (not bOrderedTargetInRange)
	{
		return WeaponTarget;
	}
	bOutIsAttackOrderTarget = true;
	OutTargetLocation = OrderedTargetLocation;
	return M_TargetActor;
}

ESquadIdleAnimationPose ASquadUnit::GetAssignedCoverAnimationPose() const
{
	return SquadUnitCoverMoveStatics::GetCoverAnimationPose(M_CoverRuntimeState.AssignedCoverPoint.CoverType);
}

bool ASquadUnit::GetShouldRevalidateCoverLane(
	const AActor& TargetActor,
	const FVector& TargetLocation) const
{
	constexpr float TargetLaneRevalidationDistance = 100.0f;
	return M_CoverValidatedTarget.Get() != &TargetActor ||
		FVector::DistSquared(M_CoverValidatedTargetLocation, TargetLocation) >=
		FMath::Square(TargetLaneRevalidationDistance);
}

void ASquadUnit::RecordValidatedCoverTarget(AActor* TargetActor, const FVector& TargetLocation)
{
	M_CoverValidatedTarget = TargetActor;
	M_CoverValidatedTargetLocation = TargetLocation;
}

void ASquadUnit::OnSquadInitsData_OverwriteArmorAndResistance(const float MyMaxHealth) const
{
	if (OverwriteUnitArmorAndResistance.ResistancePresetType == EResistancePresetType::None)
	{
		return;
	}
	const float NewMaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(
		MyMaxHealth * OverwriteUnitArmorAndResistance.HealthMlt, 10);
	const FResistanceAndDamageReductionData OverwriteData = FUnitResistanceDataHelpers::GetResistancePresetOfType(
		OverwriteUnitArmorAndResistance.ResistancePresetType, NewMaxHealth);
	HealthComponent->InitHealthAndResistance(OverwriteData, NewMaxHealth);
}

void ASquadUnit::OnUnitEnteredLeftCargo(UCargo* CargoComponentEntered, const bool bEnteredCargo) const
{
	if (not IsValid(CargoComponentEntered) || not GetIsValidWeapon())
	{
		return;
	}
	if (not IsValid(CargoComponentEntered->GetOwner()))
	{
		return;
	}
	M_InfantryWeapon->RegisterIgnoreActor(CargoComponentEntered->GetOwner(), bEnteredCargo);
}

void ASquadUnit::SetIsHiddenInCargo(const bool bIsHidden)
{
	if (not bIsHidden)
	{
		for (const TWeakObjectPtr<USceneComponent>& HiddenPart : M_PartsHiddenInCargo)
		{
			if (HiddenPart.IsValid())
			{
				HiddenPart->SetHiddenInGame(false);
			}
		}
		M_PartsHiddenInCargo.Reset();
		return;
	}
	USkeletalMeshComponent* const SoldierMesh = GetMesh();
	if (not M_PartsHiddenInCargo.IsEmpty() || not IsValid(SoldierMesh))
	{
		return;
	}
	TArray<USceneComponent*> Parts;
	SoldierMesh->GetChildrenComponents(true, Parts);
	Parts.Add(SoldierMesh);
	for (USceneComponent* const Part : Parts)
	{
		// Parts that are hidden for their own reason stay out of the list, so leaving does not show them.
		if (IsValid(Part) && not Part->bHiddenInGame)
		{
			Part->SetHiddenInGame(true);
			M_PartsHiddenInCargo.Add(Part);
		}
	}
}

void ASquadUnit::PlaySpatialVoiceLine(const ERTSVoiceLine VoiceLineType, const bool bIgnorePlayerCooldown) const
{
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	SpatialVoiceLinePlayer->PlaySpatialVoiceLine(VoiceLineType, GetActorLocation(), bIgnorePlayerCooldown);
}

int32 ASquadUnit::GetOwningPlayer() const
{
	if (!IsValid(RTSComponent))
	{
		return -1;
	}
	return RTSComponent->GetOwningPlayer();
}

bool ASquadUnit::GetIsSquadUnitIdleAndNotEvading() const
{
	if (M_ActiveCommand == EAbilityID::IdNoAbility_MoveToEvasionLocation)
	{
		// sq unit is evading.
		return false;
	}
	if (M_ActiveCommand == EAbilityID::IdHeal)
	{
		// A medic on its way to a patient or healing it; its squad is idle, the unit is not.
		return false;
	}
	if (GetIsValidSquadController())
	{
		// Check for other abilities.
		return M_SquadController->GetIsUnitIdle();
	}
	return true;
}

bool ASquadUnit::GetIsPathFollowingActive() const
{
	// Silent: a unit without an AI controller simply is not path following.
	if (not IsValid(M_AISquadUnit))
	{
		return false;
	}
	return M_AISquadUnit->GetMoveStatus() != EPathFollowingStatus::Idle;
}

void ASquadUnit::MoveToEvasionLocation(const FVector& EvasionLocation)
{
	constexpr EAbilityID AbilityNoSquadLogic = EAbilityID::IdNoAbility_MoveToEvasionLocation;
	ExecuteMoveToSelfPathFinding(EvasionLocation, AbilityNoSquadLogic, true);
	if (not GetIsPathFollowingActive())
	{
		return;
	}
	// A walk he was still on is aborted inside that call, and its report resets the active command. Without the
	// evasion marker the next contact with the vehicle would restart him at once, up to several times per frame.
	M_ActiveCommand = AbilityNoSquadLogic;
	M_EvasionRequestID = M_AISquadUnit->GetCurrentMoveRequestID();
}

void ASquadUnit::Force_TerminateMovement()
{
	TerminateMovementCommand();
}

TObjectPtr<ASquadController> ASquadUnit::GetSquadControllerChecked() const
{
	if (not GetIsValidSquadController())
	{
		return nullptr;
	}

	return M_SquadController;
}

TObjectPtr<AAISquadUnit> ASquadUnit::GetAISquadUnitChecked()
{
	if (!IsValid(M_AISquadUnit))
	{
		// A client holds no AI controllers: the host moves the soldiers.
		if (FRTSNetRole::GetIsConnectedClient(*this))
		{
			return nullptr;
		}
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_AISquadUnit",
		                                                      "ASquadUnit::GetAISquadUnitChecked");
		// Attempt repair.
		if (UWorld* World = GetWorld())
		{
			TObjectPtr<AAISquadUnit> NewAIController = World->SpawnActor<AAISquadUnit>();
			if (IsValid(NewAIController))
			{
				NewAIController->Possess(this);
				M_AISquadUnit = NewAIController;
				return NewAIController;
			}
		}
		return nullptr;
	}
	return M_AISquadUnit;
}

void ASquadUnit::SetSquadController(ASquadController* SquadController)
{
	M_SquadController = SquadController;
	TWeakObjectPtr<ASquadUnit> WeakThis(this);
	auto CallOnDataLoaded = [WeakThis]()-> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->OnDataLoaded_InitExperienceWorth();
	};
	if (M_SquadController)
	{
		M_SquadController->SquadDataCallbacks.CallbackOnSquadDataLoaded(CallOnDataLoaded, this);
	}
	if (GetIsValidSpatialVoiceLinePlayer())
	{
		SpatialVoiceLinePlayer->OnSquadSet_SetupIdleVoiceLineCheck();
	}
}

UWeaponState* ASquadUnit::GetWeaponState() const
{
	if (!IsValid(M_InfantryWeapon))
	{
		return nullptr;
	}
	TArray<UWeaponState*> Weapons = M_InfantryWeapon->GetWeapons();
	if (Weapons.Num() == 0 || !IsValid(Weapons[0]))
	{
		return nullptr;
	}
	return Weapons[0];
}

bool ASquadUnit::GetHasSecondaryWeapon(bool& OutIsSecondaryWpCompValid)
{
	if (!GetIsValidSecondaryWeapon())
	{
		OutIsSecondaryWpCompValid = false;
		return false;
	}
	// We do have a component that is valid regardless of whether it has a loaded weapon;
	// This lets the squad controller know that this unit can have a secondary weapon (at this component).
	OutIsSecondaryWpCompValid = true;
	return M_SecondaryWeapon->GetHasSecondaryWeapon();
}

#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit_OnSpecificTargetInRange.inl"
ERTSNavAgents ASquadUnit::GetRTSNavAgentType() const
{
	return NavAgentType;
}

void ASquadUnit::GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const
{
	for (const FVector& Offset : AimOffsetPoints)
	{
		OutLocalOffsets.Add(Offset);
	}
}

void ASquadUnit::OnWeaponKilledTarget(AActor* KilledActor) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (GetIsValidSquadController())
	{
		M_SquadController->OnSquadUnitKilledActor(KilledActor);
	}
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) && not FRTSPlayerStates::IsLocalPlayer(this, OwningPlayer))
	{
		FRTSNetEventNotes::NotePlayerNotice(OwningPlayer, ERTSNetNoticeKind::Spatial,
			uint8(ERTSVoiceLine::EnemyDestroyed), this);
		return;
	}
	if (GetIsSelected())
	{
		// If selected; Queue the voice line to play over radio.
		SpatialVoiceLinePlayer->PlayVoiceLineOverRadio(ERTSVoiceLine::EnemyDestroyed, false, true);
		return;
	}
	// If not selected; play the voice line spatial. Stop any other spatial audio.
	SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::EnemyDestroyed, GetActorLocation(), false);
}

void ASquadUnit::OnWeaponFire()
{
	// A replay can outlive the squad. Never feed an animation back into the patrol/attack orders.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		// The voices of selected and ordered squads sound different in a fight.
		if (GetIsValidRTSComponent())
		{
			RTSComponent->SetUnitInCombat(true);
		}
		if (M_SquadController && IsValid(M_SquadController->GetRTSComponent()))
		{
			M_SquadController->GetRTSComponent()->SetUnitInCombat(true);
		}
		PlaySpatialVoiceLine(ERTSVoiceLine::Fire, true);
		return;
	}
	if (GetIsValidRTSComponent())
	{
		RTSComponent->SetUnitInCombat(true);
	}
	if (M_SquadController)
	{
		M_SquadController->OnSquadUnitInCombat();
	}
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::Fire, GetActorLocation(), true);
}

void ASquadUnit::OnProjectileHit(const bool bBounced)
{
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	if (bBounced)
	{
		SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::ShotBounced, GetActorLocation(), false);
	}
	else
	{
		SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::ShotConnected, GetActorLocation(), false);
	}
}

void ASquadUnit::BeginPlay_BindToOwningPlayerChanges()
{
	if (not IsValid(RTSComponent))
	{
		return;
	}
	RTSComponent->OnOwningPlayerChanged.AddUObject(this, &ASquadUnit::OnOwningPlayerChanged);
}

void ASquadUnit::OnOwningPlayerChanged(const uint8 /*OldOwningPlayer*/, const uint8 NewOwningPlayer)
{
	OwningPlayer = NewOwningPlayer;
	FRTS_CollisionSetup::SetupInfantryCapsuleCollision(GetCapsuleComponent(), NewOwningPlayer);
	if (IsValid(M_InfantryWeapon))
	{
		M_InfantryWeapon->SetOwningPlayer(NewOwningPlayer);
	}
	UpdateHostileMarker();
	FRTS_TeamColor::RefreshSoldierTeamColor(*this);
}

void ASquadUnit::UpdateHostileMarker() const
{
	if (not IsValid(SelectionComponent) || not IsValid(RTSComponent))
	{
		return;
	}
	const bool bShowHostileMarker = FRTSPlayers::HasMatchRoles()
		? FRTSPlayers::AreHostile(FRTSPlayerStates::GetLocalPlayer(this), RTSComponent->GetOwningPlayer())
		: FRTSPlayers::IsHostileToHuman(RTSComponent->GetOwningPlayer());
	SelectionComponent->SetShowHostileMarker(bShowHostileMarker);
}

void ASquadUnit::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_BindToOwningPlayerChanges();
	UpdateHostileMarker();
	FRTS_TeamColor::RefreshSoldierTeamColor(*this);
	// A spawn point set under the terrain (or a squad grid point under a hill) starts the unit inside the landscape,
	// where it falls through the world: one trace now instead of any check later.
	// The origin is the capsule centre, so any depth under the surface already means the soldier is inside it.
	FRTSUnitGroundRecovery::TryLiftOutOfLandscape(*this, GetSoldierGroundRecoveryOriginHeight(*this), 0.0f);
	BeginPlay_SetPhysicalMaterials();
	// Find the child weapon actor component.
	BeginPlay_SetupChildActorWeaponComp();
	// The speed of the unit is passed to the anim instance once a frame by its squad controller's tick
	// (UpdateAnimationStateFromVelocity); a timer per unit used to do that several times per frame.
	BeginPlay_BindSelectionFunctions();
	// Disable navigation effects.
	BeginPlay_SetupSelectionHealthCompCollision();
	// A client's puppet stands where the host puts it: it looks for no cover and reserves none. Unregistered, the
	// cover subsystem never updates it (UpdateAutomaticCover is only called for registered soldiers).
	if (bM_IsHostDrivenPuppet)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (URTSCoverFinderWorldSubsystem* CoverSubsystem = World->GetSubsystem<URTSCoverFinderWorldSubsystem>())
		{
			CoverSubsystem->RegisterSquadUnit(this);
		}
	}
}

void ASquadUnit::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	// Anything can destroy a corpse mid-fall; a count that never comes down would end up refusing every ragdoll.
	UnitDies_SetCountsAsSimulatingRagdoll(false);
	EndStress();
	ClearCoverStateInternal(false);
	if (UWorld* World = GetWorld())
	{
		if (URTSCoverFinderWorldSubsystem* CoverSubsystem = World->GetSubsystem<URTSCoverFinderWorldSubsystem>())
		{
			CoverSubsystem->UnregisterSquadUnit(this);
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TimerHandleWeaponSwitch);
		World->GetTimerManager().ClearTimer(M_DeathTimerHandle);
	}
	if (IsValid(M_AISquadUnit))
	{
		M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
	}
	// A client's puppet comes and goes with the host's roster: its end is no death to report to the squad, which
	// would destroy itself with its last soldier.
	if (bM_IsHostDrivenPuppet)
	{
		// Counted for its owner when it began play, under the same two conditions; a puppet that is removed
		// leaves the count again.
		const bool bWasCounted = IsValid(RTSComponent) && RTSComponent->GetAddToGameState()
			&& RTSComponent->GetOwningPlayer() != 0;
		if (EndPlayReason == EEndPlayReason::Destroyed && bWasCounted)
		{
			RTSComponent->DeregisterFromGameState();
		}
		return;
	}
	// A controller that is being destroyed takes its units along (ASquadController::EndPlay_DestroyRemainingSquadUnits);
	// reporting the death back would replay the squad-lost flow on it.
	if (IsValid(SelectionComponent) && IsValid(M_SquadController) && not M_SquadController->IsActorBeingDestroyed())
	{
		// No error report as is valid.
		const bool bIsSelected = SelectionComponent->GetIsSelected();
		M_SquadController->UnitInSquadDied(this, bIsSelected, ERTSDeathType::Kinetic);
	}
}

void ASquadUnit::BeginDestroy()
{
	Super::BeginDestroy();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TimerHandleWeaponSwitch);
		World->GetTimerManager().ClearTimer(M_DeathTimerHandle);
		World->GetTimerManager().ClearTimer(M_SpawnSelectionTimerHandle);
	}
}

bool ASquadUnit::GetIsValidSpatialVoiceLinePlayer() const
{
	if (not IsValid(SpatialVoiceLinePlayer))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "SpatialVoiceLinePlayer",
		                                             "ASquadUnit::GetIsValidSpatialVoiceLinePlayer");
		return false;
	}
	return true;
}

void ASquadUnit::OnSquadSpawned(const bool bSetDisabled, const float TimeNotSelectable,
                                const FVector& SquadUnitLocation)
{
	if (bSetDisabled)
	{
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		if (IsValid(SelectionComponent))
		{
			SelectionComponent->SetCanBeSelected(false);
		}
		return;
	}

	OnSquadUnitSpawned_SetEnabled(TimeNotSelectable, SquadUnitLocation);
}

void ASquadUnit::HoldHiddenForTraining()
{
	OnSquadSpawned(true, 0.f, GetActorLocation());
	HideAttachedActorsHeldForTraining();
	UCharacterMovementComponent* CharacterMovementComponent = GetCharacterMovement();
	if (not IsValid(CharacterMovementComponent))
	{
		return;
	}
	CharacterMovementComponent->StopMovementImmediately();
	CharacterMovementComponent->DisableMovement();
	bM_IsMovementHeldForTraining = true;
}

void ASquadUnit::HideAttachedActorsHeldForTraining()
{
	// Hiding the soldier does not hide its child actors (the weapons), so they would float where it waits.
	TArray<AActor*> AttachedActors;
	constexpr bool bResetArray = true;
	constexpr bool bRecursivelyIncludeAttachedActors = true;
	GetAttachedActors(AttachedActors, bResetArray, bRecursivelyIncludeAttachedActors);
	for (AActor* AttachedActor : AttachedActors)
	{
		// Already hidden ones (a holstered weapon) are left to whatever hid them.
		if (not IsValid(AttachedActor) || AttachedActor->IsHidden())
		{
			continue;
		}
		AttachedActor->SetActorHiddenInGame(true);
		M_AttachedActorsHiddenForTraining.Add(AttachedActor);
	}
}

void ASquadUnit::ShowAttachedActorsHeldForTraining()
{
	for (const TWeakObjectPtr<AActor>& HiddenActor : M_AttachedActorsHiddenForTraining)
	{
		if (not HiddenActor.IsValid())
		{
			continue;
		}
		HiddenActor->SetActorHiddenInGame(false);
	}
	M_AttachedActorsHiddenForTraining.Reset();
}

void ASquadUnit::ReleaseMovementHeldForTraining()
{
	ShowAttachedActorsHeldForTraining();
	if (not bM_IsMovementHeldForTraining)
	{
		return;
	}
	bM_IsMovementHeldForTraining = false;
	UCharacterMovementComponent* CharacterMovementComponent = GetCharacterMovement();
	if (not IsValid(CharacterMovementComponent))
	{
		return;
	}
	CharacterMovementComponent->SetMovementMode(MOVE_Walking);
	CharacterMovementComponent->bForceNextFloorCheck = true;
}

void ASquadUnit::CancelPendingSpawnPlacement()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SpawnSelectionTimerHandle);
	}
}

void ASquadUnit::BeginParachuteDrop()
{
	bM_IsInParachuteDrop = true;
}

void ASquadUnit::EndParachuteDrop()
{
	FVector Destination;
	const bool bHasMoveOrder = TryGetMoveDestinationAfterLanding(Destination);
	bM_IsInParachuteDrop = false;
	if (not bHasMoveOrder || not IsUnitAlive())
	{
		return;
	}
	// A copy: starting the move replaces the member it is kept in.
	const FSquadUnitPlannedPosition KeptPosition = M_PlayerPlannedPosition;
	ExecutePlannedMove(KeptPosition);
}

bool ASquadUnit::TryGetMoveDestinationAfterLanding(FVector& OutDestination) const
{
	if (not bM_IsInParachuteDrop || M_ActiveCommand != EAbilityID::IdMove ||
		M_PlayerPlannedPosition.Type == ESquadPlannedPositionType::None)
	{
		return false;
	}
	OutDestination = M_PlayerPlannedPosition.Location;
	return true;
}

void ASquadUnit::StrafeToLocation(const FVector& StrafeLocation)
{
}

void ASquadUnit::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// set up the scavenger component if this unit has one.
	PostInitializeComp_InitScavengerComponent();
	// set up the spatial voice line player
	PostInitializeComp_SetupSpatialVoiceLinePlayer();
	// Set up the repair componet if this unit has one.
	PostInitializeComp_InitRepairComponent();
	// Set up the medic component if this unit has one.
	PostInitializeComp_InitMedicComponent();
	// Init owner on secondary weapon.
	PostInitializeComp_InitSecondaryWeapon();

	// Set up capsule collision
	PostInitializeComp_SetupInfantryCapsuleCollision();
	// No decals on the soldier's skeletal meshes.
	PostInitializeComp_DisableDecalsOnSkeletalMeshes();

	// Set up the reference to the M_AISquadUnit.
	PostInitializeComp_SetupAISquadUnit();
	// set squadUnitAnimInstance
	PostInitializeComp_SetupAnimBP();
	// Equipment meshes out of the distance fields and the Lumen scene (performance audit).
	RTSRenderPerf::ExcludeSmallAttachmentsFromDistanceFields(this);
}

void ASquadUnit::PostInitializeComp_InitScavengerComponent()
{
	// Setup scavenger component if this unit has one.
	M_ScavengerComponent = FindComponentByClass<UScavengerComponent>();
	if (IsValid(M_ScavengerComponent))
	{
		M_ScavengerComponent->SetSquadOwner(this);
	}
}

void ASquadUnit::PostInitializeComp_SetupSpatialVoiceLinePlayer()
{
	USquadUnitSpatialVoiceLinePlayer* NewSpatialVoiceLinePlayer =
		FindComponentByClass<USquadUnitSpatialVoiceLinePlayer>();
	if (NewSpatialVoiceLinePlayer)
	{
		SpatialVoiceLinePlayer = NewSpatialVoiceLinePlayer;
	}
}

void ASquadUnit::PostInitializeComp_InitRepairComponent()
{
	M_RepairComponent = FindComponentByClass<URepairComponent>();
	if (IsValid(M_RepairComponent))
	{
		M_RepairComponent->SetSquadOwner(this);
	}
}

void ASquadUnit::PostInitializeComp_InitMedicComponent()
{
	M_MedicComponent = FindComponentByClass<UMedicComponent>();
	if (IsValid(M_MedicComponent))
	{
		M_MedicComponent->SetSquadOwner(this);
	}
}
#if RTS_WITH_MAP_TESTS
UMedicComponent* ASquadUnit::Debug_AddMedicComponent()
{
	if (IsValid(M_MedicComponent))
	{
		return M_MedicComponent;
	}
	M_MedicComponent = NewObject<UMedicComponent>(this, TEXT("DebugMedicComponent"));
	M_MedicComponent->SetSquadOwner(this);
	M_MedicComponent->RegisterComponent();
	return M_MedicComponent;
}
#endif
bool ASquadUnit::GetIsSquadInsideCargo() const
{
	// Silent: asked about every soldier a medic considers, and a unit without a squad is in no vehicle.
	if (not IsValid(M_SquadController))
	{
		return false;
	}
	const UCargoSquad* CargoSquad = M_SquadController->FindComponentByClass<UCargoSquad>();
	return IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
}
void ASquadUnit::PostInitializeComp_InitSecondaryWeapon()
{
	if (IsValid(M_SecondaryWeapon))
	{
		M_SecondaryWeapon->InitializeOwner(this);
		return;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(this, "M_SecondaryWeapon", "ASquadUnit::PostInitializeComponents");
}
void ASquadUnit::PostInitializeComp_SetupInfantryCapsuleCollision() const
{
	const URTSComponent* MyRTSComponent = FindComponentByClass<URTSComponent>();
	if (IsValid(MyRTSComponent))
	{
		FRTS_CollisionSetup::SetupInfantryCapsuleCollision(GetCapsuleComponent(), MyRTSComponent->GetOwningPlayer());
		return;
	}
	RTSFunctionLibrary::ReportError("cannot access RTS component for squad unit."
		"\n Owner of component: " + GetName() + " does not have a RTS component."
		"function: ASquadUnit::PostInitializeComponents()");
}
void ASquadUnit::PostInitializeComp_SetupAISquadUnit()
{
	if (FRTSStartGate::Matches && FRTSStartGate::Defer(*this, &ASquadUnit::PostInitializeComp_SetupAISquadUnit))
	{
		return;
	}
	AAIController* AIController = Cast<AAIController>(GetController());
	M_AISquadUnit = Cast<AAISquadUnit>(AIController);
	if (!IsValid(M_AISquadUnit))
	{
		// A client holds no AI controllers: the host moves the soldiers.
		if (FRTSNetRole::GetIsConnectedClient(*this))
		{
			return;
		}
		// attempt repair by creating a new AI controller
		if (UWorld* World = GetWorld())
		{
			AIController = World->SpawnActor<AAISquadUnit>();
			AIController->Possess(this);
			M_AISquadUnit = Cast<AAISquadUnit>(AIController);
		}
	}
}

void ASquadUnit::PostInitializeComp_SetupAnimBP()
{
	AnimBp_SquadUnit = Cast<USquadUnitAnimInstance>(GetMesh()->GetAnimInstance());
	if (not GetIsValidAnimBpSquadUnit())
	{
		return;
	}
	AnimBp_SquadUnit->SetSquadUnitMesh(GetMesh());
	AnimBp_SquadUnit->OnCoverAnimActionChanged.BindUObject(this, &ASquadUnit::OnCoverAnimActionChanged);
}

void ASquadUnit::ExecuteMoveToSelfPathFinding(const FVector& MoveToLocation, const EAbilityID AbilityToMoveFor,
                                               const bool bUsePathfinding)
{
	CancelAutomaticCoverForCommandMovement(TEXT("ExecuteMoveToSelfPathFinding"));
	PrepareForRangeClosingMovement(AbilityToMoveFor);
	// Used to indicate what to do when move completes.
	M_ActiveCommand = AbilityToMoveFor;
	if (AbilityToMoveFor == EAbilityID::IdMove)
	{
		M_MoveReport.BeginMove();
	}
	M_UnstartedMove.Begin(MoveToLocation, GetActorLocation());
	MoveToAndBindOnCompleted(MoveToLocation, bUsePathfinding, AbilityToMoveFor);
}

void ASquadUnit::ExecuteMoveAlongPath(const FNavPathSharedPtr& Path, const EAbilityID AbilityToMoveFor)
{
	ClearPlayerPlannedPosition();
	CancelAutomaticCoverForCommandMovement(TEXT("ExecuteMoveAlongPath"));
	if (!GetIsValidAISquadUnit() || !Path.IsValid())
		return;

	PrepareForRangeClosingMovement(AbilityToMoveFor);
	M_ActiveCommand = AbilityToMoveFor;
	if (AbilityToMoveFor == EAbilityID::IdMove)
	{
		M_MoveReport.BeginMove();
	}
	M_CurrentPath = Path;
	M_UnstartedMove.Begin(Path->GetDestinationLocation(), GetActorLocation());

	// Move along the path.
	FAIMoveRequest MoveRequest;
	MoveRequest.SetUsePathfinding(false);
	MoveRequest.SetAcceptanceRadius(DeveloperSettings::GamePlay::Navigation::SquadUnitAcceptanceRadius);
	MoveRequest.SetGoalLocation(Path->GetDestinationLocation());

	const FAIRequestID RequestID = M_AISquadUnit->RequestMove(MoveRequest, Path);
	if (AbilityToMoveFor == EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		M_RangeClosingRequestID = RequestID;
	}
	if (not RequestID.IsValid())
	{
		OnMoveToSelfPathFindingFailed(
			EPathFollowingRequestResult::Failed,
			Path->GetDestinationLocation(),
			AbilityToMoveFor);
		return;
	}

	// Bind OnMoveCompleted.
	if (!M_AISquadUnit->ReceiveMoveCompleted.IsAlreadyBound(this, &ASquadUnit::OnMoveCompleted))
	{
		M_AISquadUnit->ReceiveMoveCompleted.AddDynamic(this, &ASquadUnit::OnMoveCompleted);
	}
}

void ASquadUnit::TerminateMovementCommand()
{
	CancelCoverWalkForTerminatedMovement();
	M_ActiveCommand = EAbilityID::IdIdle;

	// Also unbinds the OnMoveCompleted function.
	StopMovementAndClearPath();
}

void ASquadUnit::TerminateMovementCommandDoNotKillVelocity()
{
	CancelCoverWalkForTerminatedMovement();
	if (bM_IsInParachuteDrop)
	{
		// He is not walking, so there is nothing to hand over: only forget the move he was to start after landing.
		M_ActiveCommand = EAbilityID::IdIdle;
	}
	if (GetIsValidAISquadUnit())
	{
		M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
		M_CurrentPath.Reset();
	}
}

void ASquadUnit::MoveToAndBindOnCompleted(const FVector& MoveToLocation, const bool bUsePathfinding,
                                           const EAbilityID MoveContext)
{
	ClearPlayerPlannedPosition();
	CancelAutomaticCoverForCommandMovement(TEXT("MoveToAndBindOnCompleted"));
	if (!GetIsValidAISquadUnit())
	{
		return;
	}

	EPathFollowingRequestResult::Type Result = EPathFollowingRequestResult::Failed;
	if (bUsePathfinding)
	{
		FAIMoveRequest MoveRequest(MoveToLocation);
		FRTSNavigationHelpers::ConfigureMoveRequestForPartialPathFinding(MoveRequest);
		MoveRequest.SetAcceptanceRadius(DeveloperSettings::GamePlay::Navigation::SquadUnitAcceptanceRadius);
		MoveRequest.SetReachTestIncludesAgentRadius(true);
		MoveRequest.SetCanStrafe(false);
		MoveRequest.SetNavigationFilter(M_AISquadUnit->GetDefaultNavigationFilterClass());
		Result = M_AISquadUnit->MoveTo(MoveRequest);
	}
	else
	{
		Result = M_AISquadUnit->MoveToLocation(
			MoveToLocation,
			DeveloperSettings::GamePlay::Navigation::SquadUnitAcceptanceRadius,
			true,
			false,
			false,
			true,
			nullptr,
			true);
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		if (MoveContext == EAbilityID::IdNoAbility_MoveCloserToTarget)
		{
			RestoreCombatAbilityAfterRangeClosing();
		}
		if (MoveContext == EAbilityID::IdRetreat || MoveContext == EAbilityID::IdMove)
		{
			ReportUnstartedMoveNextTick(MoveContext);
		}
		return;
	}

	if (Result != EPathFollowingRequestResult::RequestSuccessful)
	{
		OnMoveToSelfPathFindingFailed(Result, MoveToLocation, MoveContext);
		return;
	}
	if (MoveContext == EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		M_RangeClosingRequestID = M_AISquadUnit->GetCurrentMoveRequestID();
	}
	if (!M_AISquadUnit->ReceiveMoveCompleted.IsAlreadyBound(this, &ASquadUnit::OnMoveCompleted))
	{
		M_AISquadUnit->ReceiveMoveCompleted.AddDynamic(this, &ASquadUnit::OnMoveCompleted);
	}
}

void ASquadUnit::MoveToActorAndBindOnCompleted(
	AActor* TargetActor,
	const float AcceptanceRadius,
	const EAbilityID AbilityToMoveFor)
{
	ClearPlayerPlannedPosition();
	CancelAutomaticCoverForCommandMovement(TEXT("MoveToActorAndBindOnCompleted"));
	if (!GetIsValidAISquadUnit() || !IsValid(TargetActor))
	{
		OnMoveToActorRequestFailed(TargetActor, AbilityToMoveFor, true,
		                           EPathFollowingRequestResult::Type::Failed);
		return;
	}
	// Clear any existing movement/delegates
	StopMovementAndClearPath();
	// Remember which ability we're performing so OnMoveCompleted can branch on it
	M_ActiveCommand = AbilityToMoveFor;
	// Build the move request toward an actor (which will auto-update if the actor moves)
	constexpr bool bAllowPartialPath = true;
	const FAIMoveRequest MoveRequest = CreateMoveToActorRequest(
		TargetActor, AcceptanceRadius, bAllowPartialPath);
	// Issue the request and grab the generated path (optional)
	FNavPathSharedPtr OutPath;
	const EPathFollowingRequestResult::Type Result =
		M_AISquadUnit->MoveTo(MoveRequest, &OutPath);
	if (Result != EPathFollowingRequestResult::RequestSuccessful)
	{
		OnMoveToActorRequestFailed(
			TargetActor, AbilityToMoveFor, false, Result);
		return;
	}
	// Bind our standard completion handler
	if (!M_AISquadUnit->ReceiveMoveCompleted.IsAlreadyBound(this, &ASquadUnit::OnMoveCompleted))
	{
		M_AISquadUnit->ReceiveMoveCompleted.AddDynamic(this, &ASquadUnit::OnMoveCompleted);
	}
}

void ASquadUnit::ExecuteAttackCommand(AActor* TargetActor, const bool bIsAutonomousOrder)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_TargetActor = TargetActor;
	bM_IsAttackOrderAutonomous = bIsAutonomousOrder;
	M_ActiveCommand = EAbilityID::IdAttack;
	M_CombatAbilityBeforeRangeClosing = EAbilityID::IdAttack;
	M_RangeClosingRequestID = FAIRequestID::InvalidRequest;
	if (GetIsValidWeapon())
	{
		M_InfantryWeapon->SetEngageSpecificTarget(TargetActor);
	}
}

void ASquadUnit::ExecuteAttackGroundCommand(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_ActiveCommand = EAbilityID::IdAttackGround;
	M_CombatAbilityBeforeRangeClosing = EAbilityID::IdAttackGround;
	M_RangeClosingRequestID = FAIRequestID::InvalidRequest;
	M_AttackGroundLocation = TargetLocation;
	M_EmplacementOperation.bIsRefusedForAttackGroundOrder = false;
	if (TryGiveAttackGroundToEmplacement(TargetLocation))
	{
		// His hands stay on the gun: his own weapon gets no order, so it cannot walk him away from the gun either.
		return;
	}
	if (GetIsValidWeapon())
	{
		M_InfantryWeapon->SetEngageGroundLocation(TargetLocation);
	}
}

bool ASquadUnit::TryGiveAttackGroundToEmplacement(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	ARTSTrenchModification* TrenchPosition = GetOperatedTrenchPosition();
	if (not IsValid(TrenchPosition))
	{
		return false;
	}
	if (TrenchPosition->TryTakeAttackGroundOrder(TargetLocation))
	{
		return true;
	}
	// Beyond the gun: he fights the order with his own weapon, from the socket if that reaches.
	M_EmplacementOperation.bIsRefusedForAttackGroundOrder = true;
	TrenchPosition->ReleaseOperator();
	return false;
}

ARTSTrenchModification* ASquadUnit::GetOperatedTrenchPosition() const
{
	return Cast<ARTSTrenchModification>(M_EmplacementOperation.Emplacement.Get());
}

bool ASquadUnit::GetIsEmplacementRefusedForOrder() const
{
	FVector OrderedGround;
	return M_EmplacementOperation.bIsRefusedForAttackGroundOrder && GetActiveAttackGroundLocation(OrderedGround);
}

bool ASquadUnit::GetActiveAttackGroundLocation(FVector& OutGroundLocation) const
{
	const bool bIsAttackingGround = M_ActiveCommand == EAbilityID::IdAttackGround ||
		(M_ActiveCommand == EAbilityID::IdNoAbility_MoveCloserToTarget &&
		 M_CombatAbilityBeforeRangeClosing == EAbilityID::IdAttackGround);
	OutGroundLocation = M_AttackGroundLocation;
	return bIsAttackingGround;
}

void ASquadUnit::TerminateAttackGroundCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_EmplacementOperation.bIsRefusedForAttackGroundOrder = false;
	if (ARTSTrenchModification* TrenchPosition = GetOperatedTrenchPosition())
	{
		TrenchPosition->ClearAttackGroundOrder();
	}
	if (M_ActiveCommand == EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		// Unit was moving closer to target.
		StopMovementAndClearPath();
		Debug_Weapons("Terminate attack GRND; stop moving closer", FColor::Red);
	}
	M_ActiveCommand = EAbilityID::IdIdle;
	M_CombatAbilityBeforeRangeClosing = EAbilityID::IdNoAbility;
	M_RangeClosingRequestID = FAIRequestID::InvalidRequest;
	Debug_Weapons("Terminate attack ground; idle", FColor::Red);
	if (GetIsValidWeapon())
	{
		M_InfantryWeapon->SetAutoEngageTargets(false);
	}
}

void ASquadUnit::TerminateAttackCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (M_ActiveCommand == EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		// Unit was moving closer to target.
		StopMovementAndClearPath();
		Debug_Weapons("Terminate attack; stop moving closer", FColor::Red);
	}
	M_ActiveCommand = EAbilityID::IdIdle;
	M_CombatAbilityBeforeRangeClosing = EAbilityID::IdNoAbility;
	M_RangeClosingRequestID = FAIRequestID::InvalidRequest;
	Debug_Weapons("Terminate attack; idle", FColor::Red);
	if (GetIsValidWeapon())
	{
		M_InfantryWeapon->SetAutoEngageTargets(false);
	}
}

void ASquadUnit::ExecutePatrol(const FVector& StartLocation, const FVector& PatrolToLocation)
{
	M_ActiveCommand = EAbilityID::IdPatrol;
	M_LastPatrolMoveTimeOut = 0.f;
	M_PatrolState.PatrolStartLocation = StartLocation;
	M_PatrolState.PatrolEndLocation = PatrolToLocation;
	M_PatrolState.bIsToEndPatrolActive = true;
	MoveToAndBindOnCompleted(PatrolToLocation, true, EAbilityID::IdPatrol);
}

void ASquadUnit::TerminatePatrol()
{
	// Also unbinds the OnMoveCompleted function.
	StopMovementAndClearPath();
	M_ActiveCommand = EAbilityID::IdIdle;
}

void ASquadUnit::ExecuteMarch(const FVector& StartLocation, const FVector& MarchToLocation)
{
	M_ActiveCommand = EAbilityID::IdMarch;
	M_LastPatrolMoveTimeOut = 0.f;
	M_PatrolState.PatrolStartLocation = StartLocation;
	M_PatrolState.PatrolEndLocation = MarchToLocation;
	M_PatrolState.bIsToEndPatrolActive = true;
	ApplyMarchSpeed();
	if (GetIsValidAnimBpSquadUnit())
	{
		AnimBp_SquadUnit->StartMarchAnimation();
	}
	MoveToAndBindOnCompleted(MarchToLocation, true, EAbilityID::IdMarch);
}

void ASquadUnit::TerminateMarch()
{
	// Also unbinds the OnMoveCompleted function.
	StopMovementAndClearPath();
	RemoveMarchSpeed();
	if (GetIsValidAnimBpSquadUnit())
	{
		AnimBp_SquadUnit->StopMarchAnimation();
	}
	M_ActiveCommand = EAbilityID::IdIdle;
}

void ASquadUnit::ApplyMarchSpeed()
{
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	const bool bAlreadyApplied = M_AppliedMarchSpeedMultiplier != 1.0f;
	if (not IsValid(UnitMovement) || bAlreadyApplied)
	{
		return;
	}
	constexpr float MinimumMarchSpeedMultiplier = 0.05f;
	M_AppliedMarchSpeedMultiplier = FMath::Clamp(MarchSpeedMultiplier, MinimumMarchSpeedMultiplier, 1.0f);
	if (M_MarchSpeedOverrideCms > 0.0f && UnitMovement->MaxWalkSpeed > KINDA_SMALL_NUMBER)
	{
		// A convoy sets the pace: the march may be faster than the soldier's own walk.
		constexpr float MaximumMarchOverrideMultiplier = 3.0f;
		M_AppliedMarchSpeedMultiplier = FMath::Clamp(M_MarchSpeedOverrideCms / UnitMovement->MaxWalkSpeed,
		                                             MinimumMarchSpeedMultiplier, MaximumMarchOverrideMultiplier);
		if (M_AppliedMarchSpeedMultiplier == 1.0f)
		{
			// Exactly the walk speed: nudge it so the march still counts as applied and is undone later.
			constexpr float UnityMultiplierNudge = 0.999f;
			M_AppliedMarchSpeedMultiplier = UnityMultiplierNudge;
		}
	}
	ScaleMovementSpeed(M_AppliedMarchSpeedMultiplier, M_AppliedMarchSpeedMultiplier);
	M_MarchedMaxWalkSpeed = UnitMovement->MaxWalkSpeed;
	M_MarchedMaxAcceleration = UnitMovement->MaxAcceleration;
}

void ASquadUnit::RemoveMarchSpeed()
{
	const UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	const float AppliedSpeedMultiplier = M_AppliedMarchSpeedMultiplier;
	M_AppliedMarchSpeedMultiplier = 1.0f;
	if (not IsValid(UnitMovement) || AppliedSpeedMultiplier == 1.0f)
	{
		return;
	}
	RemoveTrackedSpeedFactor(AppliedSpeedMultiplier, M_MarchedMaxWalkSpeed, M_MarchedMaxAcceleration);
}

void ASquadUnit::ScaleMovementSpeed(const float WalkSpeedScale, const float AccelerationScale)
{
	if (WalkSpeedScale <= 0.0f || AccelerationScale <= 0.0f)
	{
		RTSFunctionLibrary::ReportError(
			"A movement speed factor must be above zero, it is taken out again by dividing: " + GetName());
		return;
	}
	M_ActiveWalkSpeedScale *= WalkSpeedScale;
	M_ActiveAccelerationScale *= AccelerationScale;
	MultiplyMovementSpeed(WalkSpeedScale, AccelerationScale);
}

void ASquadUnit::SetBaseMovementSpeed(const float BaseMaxWalkSpeed, const float BaseMaxAcceleration)
{
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	if (not IsValid(UnitMovement))
	{
		return;
	}
	const float NewMaxWalkSpeed = BaseMaxWalkSpeed * M_ActiveWalkSpeedScale;
	const float NewMaxAcceleration = BaseMaxAcceleration * M_ActiveAccelerationScale;
	const bool bHadWalkSpeed = UnitMovement->MaxWalkSpeed > KINDA_SMALL_NUMBER;
	const bool bHadAcceleration = UnitMovement->MaxAcceleration > KINDA_SMALL_NUMBER;
	MultiplyMovementSpeed(bHadWalkSpeed ? NewMaxWalkSpeed / UnitMovement->MaxWalkSpeed : 1.0f,
	                      bHadAcceleration ? NewMaxAcceleration / UnitMovement->MaxAcceleration : 1.0f);
	UnitMovement->MaxAcceleration = NewMaxAcceleration;
	if (bM_HasWalkSpeedOverride)
	{
		// The fixed walk speed stays; the new base takes effect when it is cleared.
		M_BaseWalkSpeedUnderOverride = BaseMaxWalkSpeed;
		return;
	}
	UnitMovement->MaxWalkSpeed = NewMaxWalkSpeed;
}

void ASquadUnit::ScaleBaseWalkSpeed(const float WalkSpeedScale)
{
	constexpr float UnchangedAcceleration = 1.0f;
	M_BaseWalkSpeedUnderOverride *= WalkSpeedScale;
	MultiplyMovementSpeed(WalkSpeedScale, UnchangedAcceleration);
}

void ASquadUnit::SetWalkSpeedOverride(const float FixedMaxWalkSpeed)
{
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	if (not IsValid(UnitMovement) || FixedMaxWalkSpeed <= 0.0f)
	{
		return;
	}
	if (not bM_HasWalkSpeedOverride)
	{
		// The active effects are divided out: one that ends while the speed is fixed must not come back after it.
		M_BaseWalkSpeedUnderOverride = UnitMovement->MaxWalkSpeed / FMath::Max(M_ActiveWalkSpeedScale, KINDA_SMALL_NUMBER);
		bM_HasWalkSpeedOverride = true;
	}
	UnitMovement->MaxWalkSpeed = FixedMaxWalkSpeed;
}

void ASquadUnit::ClearWalkSpeedOverride()
{
	if (not bM_HasWalkSpeedOverride)
	{
		return;
	}
	bM_HasWalkSpeedOverride = false;
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	if (not IsValid(UnitMovement))
	{
		return;
	}
	const float RestoredMaxWalkSpeed = M_BaseWalkSpeedUnderOverride * M_ActiveWalkSpeedScale;
	UnitMovement->MaxWalkSpeed = RestoredMaxWalkSpeed;
	// The march and the stress recognise the speed as theirs again when they end.
	M_MarchedMaxWalkSpeed = RestoredMaxWalkSpeed;
	M_Stress.StressedMaxWalkSpeed = RestoredMaxWalkSpeed;
}

void ASquadUnit::MultiplyMovementSpeed(const float WalkSpeedFactor, const float AccelerationFactor)
{
	UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	if (not IsValid(UnitMovement))
	{
		return;
	}
	if (not bM_HasWalkSpeedOverride)
	{
		UnitMovement->MaxWalkSpeed *= WalkSpeedFactor;
	}
	UnitMovement->MaxAcceleration *= AccelerationFactor;
	// The march and the stress take their factor out only while the speed is still the one they left behind.
	M_MarchedMaxWalkSpeed *= WalkSpeedFactor;
	M_MarchedMaxAcceleration *= AccelerationFactor;
	M_Stress.StressedMaxWalkSpeed *= WalkSpeedFactor;
	M_Stress.StressedMaxAcceleration *= AccelerationFactor;
}

void ASquadUnit::RemoveTrackedSpeedFactor(const float AppliedFactor, const float TrackedMaxWalkSpeed,
                                          const float TrackedMaxAcceleration)
{
	constexpr float SpeedComparisonTolerance = 0.5f;
	const UCharacterMovementComponent* UnitMovement = GetCharacterMovement();
	if (not IsValid(UnitMovement) || AppliedFactor <= 0.0f)
	{
		return;
	}
	const float InverseFactor = 1.0f / AppliedFactor;
	M_ActiveWalkSpeedScale *= InverseFactor;
	M_ActiveAccelerationScale *= InverseFactor;
	// Something else set his speed to a fixed value in the meantime; that value already left this effect out.
	const bool bIsWalkSpeedUntouched = FMath::IsNearlyEqual(UnitMovement->MaxWalkSpeed, TrackedMaxWalkSpeed,
	                                                        SpeedComparisonTolerance);
	const bool bIsAccelerationUntouched = FMath::IsNearlyEqual(UnitMovement->MaxAcceleration, TrackedMaxAcceleration,
	                                                           SpeedComparisonTolerance);
	constexpr float Unchanged = 1.0f;
	MultiplyMovementSpeed(bIsWalkSpeedUntouched ? InverseFactor : Unchanged,
	                      bIsAccelerationUntouched ? InverseFactor : Unchanged);
}

void ASquadUnit::SetMarchSpeedOverride(const float MarchWalkSpeedCms)
{
	const float NewOverride = FMath::Max(0.0f, MarchWalkSpeedCms);
	if (FMath::IsNearlyEqual(NewOverride, M_MarchSpeedOverrideCms))
	{
		return;
	}
	const bool bIsMarching = M_ActiveCommand == EAbilityID::IdMarch;
	if (bIsMarching)
	{
		RemoveMarchSpeed();
	}
	M_MarchSpeedOverrideCms = NewOverride;
	if (bIsMarching)
	{
		ApplyMarchSpeed();
	}
}

bool ASquadUnit::RedirectMarch(const FVector& NewMarchToLocation)
{
	if (M_ActiveCommand != EAbilityID::IdMarch)
	{
		return false;
	}
	M_PatrolState.PatrolStartLocation = GetActorLocation();
	M_PatrolState.PatrolEndLocation = NewMarchToLocation;
	M_PatrolState.bIsToEndPatrolActive = true;
	M_LastPatrolMoveTimeOut = 0.f;
	bM_IsRedirectingMarch = true;
	MoveToAndBindOnCompleted(NewMarchToLocation, true, EAbilityID::IdMarch);
	bM_IsRedirectingMarch = false;
	return true;
}

void ASquadUnit::ExecuteSwitchWeapon()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	bool bValidSecondaryWeapon = false;
	if (!GetHasSecondaryWeapon(bValidSecondaryWeapon) || !bValidSecondaryWeapon)
	{
		const FString SquadName = GetIsValidSquadController() ? M_SquadController->GetName() : "No Squad Controller";
		RTSFunctionLibrary::ReportError("Squad unit ordered to execute switch weapon but has no secondary weapon!"
			"\n Unit: " + GetName() +
			"\n of squad controller: " + SquadName);
		return;
	}
	if (!GetIsWeaponSwitchAllowedToStart())
	{
		return;
	}
	// Start weapon switch sequence.
	bM_IsSwitchingWeapon = true;
	M_ActiveCommand = EAbilityID::IdSwitchWeapon;
	TSoftClassPtr<AInfantryWeaponMaster> SecondaryWeaponClass = M_SecondaryWeapon->GetWeaponClass();
	EWeaponName SecondaryWeaponName = M_SecondaryWeapon->GetWeaponName();
	if (SecondaryWeaponClass.IsValid())
	{
		// Already loaded.
		OnSecondaryWeaponLoaded(SecondaryWeaponName, SecondaryWeaponClass);
	}
	else
	{
		// Asynchronously load the soft class.
		FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
		StreamableManager.RequestAsyncLoad(SecondaryWeaponClass.ToSoftObjectPath(),
		                                   FStreamableDelegate::CreateUObject(
			                                   this, &ASquadUnit::OnSecondaryWeaponLoaded, SecondaryWeaponName,
			                                   SecondaryWeaponClass));
	}
}

void ASquadUnit::TerminateSwitchWeapon()
{
	// Because of this, after switching the unit will no longer call done executing command on the squad controller.
	M_ActiveCommand = EAbilityID::IdIdle;
}

void ASquadUnit::ExecuteRotateTowards(const FRotator& RotateToRotator)
{
	M_ActiveCommand = EAbilityID::IdRotateTowards;
	SetActorRotation(RotateToRotator);
	OnCommandComplete();
}

void ASquadUnit::SetOwningPlayerAndStartFow(const int32 NewOwningPlayer, const float NewVisionRange)
{
	OwningPlayer = NewOwningPlayer;
	FowComponent = NewObject<UFowComp>(this, TEXT("FowComponent"));
	if (not IsValid(FowComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "FowComponent", "ASquadUnit::SetOwwningPlayerAndStartFow");
	}

	FowComponent->RegisterComponent();
	// Human units contribute to allied fog.
	// The unit either has a vision bubble or is hidden/shown depending on their fow position.
	// Note that squad units of the enemy should always have a vision radius and hence are passiveEnemyVision.
	const EFowBehaviour FowBehaviour = FRTSPlayers::IsHumanPlayer(OwningPlayer)
		                                   ? EFowBehaviour::Fow_Active
		                                   : EFowBehaviour::Fow_PassiveEnemyVision;
	FowComponent->SetVisionRadius(NewVisionRange);
	// No start immediately as this SquadUnit could have been async loaded and does not participate yet.
	FowComponent->StartFow(FowBehaviour, false);
}

void ASquadUnit::SetFowVisionRadius(const float NewVisionRange) const
{
	if (not IsValid(FowComponent))
	{
		return;
	}
	FowComponent->SetVisionRadius(NewVisionRange);
}

bool ASquadUnit::GetIsValidSquadController() const
{
	if (IsValid(M_SquadController))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_SquadController",
	                                                      "ASquadUnit::GetIsValidSquadController");
	return false;
}

bool ASquadUnit::GetIsValidOptimizationComp() const
{
	if (IsValid(M_OptimizationComp))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_OptimizationComp",
	                                                      "ASquadUnit::GetIsValidOptimizationComp");
	return false;
}

bool ASquadUnit::GetIsValidAnimBpSquadUnit() const
{
	if (IsValid(AnimBp_SquadUnit))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"AnimBp_SquadUnit",
		"ASquadUnit::GetIsValidAnimBpSquadUnit",
		this);
	return false;
}

bool ASquadUnit::GetIsValidAISquadUnit()
{
	if (IsValid(M_AISquadUnit))
	{
		return true;
	}
	// Try to repair by calling GetAISquadUnitChecked.
	return (GetAISquadUnitChecked() != nullptr);
}

bool ASquadUnit::GetIsValidSecondaryWeapon()
{
	// check for valid otherwise attempt to find component on squad unit.
	if (IsValid(M_SecondaryWeapon))
	{
		return true;
	}
	M_SecondaryWeapon = FindComponentByClass<USecondaryWeapon>();
	return IsValid(M_SecondaryWeapon);
}

bool ASquadUnit::GetIsValidChildWeaponActor()
{
	if (IsValid(M_ChildWeaponComp))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Child weapon actor is null on squad unit but attempting repair."
		"\n squad unit: " + GetName());
	M_ChildWeaponComp = FindComponentByClass<UChildActorComponent>();
	return IsValid(M_ChildWeaponComp);
}

bool ASquadUnit::GetIsValidWeapon() const
{
	if (IsValid(M_InfantryWeapon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_InfantryWeapon",
	                                                      "ASquadUnit::GetIsValidWeapon");
	return false;
}

void ASquadUnit::SetNoDeathVoiceLineOnDeath()
{
	bM_NoDeathVoiceLineOnDeath = true;
}

void ASquadUnit::SetupWeapon(AInfantryWeaponMaster* NewWeapon)
{
	if (IsValid(NewWeapon))
	{
		M_InfantryWeapon = NewWeapon;
		M_ChildWeaponComp = FindComponentByClass<UChildActorComponent>();
	}
}

void ASquadUnit::TerminatePickupWeapon()
{
	// Stop any movement towards the weapon item.
	// Also unbinds the OnMoveCompleted function.
	StopMovementAndClearPath();
	M_ActiveCommand = EAbilityID::IdIdle;
}

bool ASquadUnit::SwapWeaponsWithUnit(ASquadUnit* OtherUnit)
{
	if (not IsValid(OtherUnit))
	{
		return false;
	}
	if (not GetIsValidChildWeaponActor())
	{
		return false;
	}
	if (not OtherUnit->GetIsValidChildWeaponActor())
	{
		return false;
	}
	UChildActorComponent* OtherChildWeapon = OtherUnit->M_ChildWeaponComp;
	const TSubclassOf<AActor> ThisWeaponClass = M_ChildWeaponComp->GetChildActorClass();
	const TSubclassOf<AActor> OtherWeaponClass = OtherChildWeapon->GetChildActorClass();
	M_ChildWeaponComp->DestroyChildActor();
	OtherChildWeapon->DestroyChildActor();
	M_ChildWeaponComp->SetChildActorClass(OtherWeaponClass);
	M_ChildWeaponComp->CreateChildActor();
	OtherChildWeapon->SetChildActorClass(ThisWeaponClass);
	OtherChildWeapon->CreateChildActor();
	SetupSwappedWeapon(Cast<AInfantryWeaponMaster>(M_ChildWeaponComp->GetChildActor()));
	OtherUnit->SetupSwappedWeapon(Cast<AInfantryWeaponMaster>(OtherChildWeapon->GetChildActor()));
	return GetIsValidWeapon() && OtherUnit->GetIsValidWeapon();
}

void ASquadUnit::SetupSwappedWeapon(AInfantryWeaponMaster* NewWeapon)
{
	SetupWeapon(NewWeapon);
	if (not IsValid(NewWeapon))
	{
		return;
	}
	NewWeapon->SetupOwner(this);
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		NetCopy_CacheWeapon();
		NetCopy_NoteWeapon();
	}
	if (IsValid(RTSComponent))
	{
		NewWeapon->SetOwningPlayer(RTSComponent->GetOwningPlayer());
	}
	NewWeapon->DisableWeaponSearch(true);
	if (GetIsValidAnimBpSquadUnit())
	{
		AnimBp_SquadUnit->SetWeaponAimOffset(NewWeapon->GetAimOffsetType());
	}
	ApplyCurrentCoverWeaponState();
}

void ASquadUnit::SetWeaponToAutoEngageTargets(const bool bUseLastTarget)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		if (FRTSNetRole::BlockAutoEngage(*this))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(GetWorld());
#endif
	}
	if (not GetIsValidWeapon())
	{
		return;
	}
	M_InfantryWeapon->SetAutoEngageTargets(bUseLastTarget);
}

void ASquadUnit::StartPickupWeapon(AWeaponPickup* TargetWeaponItem)
{
	if (!IsValid(TargetWeaponItem) || !IsValid(M_ChildWeaponComp))
	{
		RTSFunctionLibrary::ReportError(
			"Either the weapon item or the child weapon component"
			" of the squad unit is null"
			"\n not able to StartPickupWeapon for unit: " + GetName());
		return;
	}
	if (!GetIsWeaponSwitchAllowedToStart())
	{
		if constexpr (DeveloperSettings::Debugging::GSquadUnit_SwitchPickUp_Weapons_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Unit cannot pick up weapon because it is still switching weapons."
			                                "\n squad unit: " + GetName(), FColor::Black);
		}
		return;
	}
	// Start Weapon switch sequence.
	bM_IsSwitchingWeapon = true;
	TSoftClassPtr<AInfantryWeaponMaster> NewWeaponClass = TargetWeaponItem->GetWeaponClass();
	EWeaponName NewWeaponName = TargetWeaponItem->GetWeaponName();
	// Make sure no new units can overlap.
	TargetWeaponItem->SetItemDisabled();
	TargetWeaponItem->Destroy();
	if (NewWeaponClass.IsValid())
	{
		// Already loaded
		OnSecondaryWeaponLoaded(NewWeaponName, NewWeaponClass);
	}
	else
	{
		// Asynchronously load the soft class
		FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
		StreamableManager.RequestAsyncLoad(NewWeaponClass.ToSoftObjectPath(),
		                                   FStreamableDelegate::CreateUObject(
			                                   this, &ASquadUnit::OnSecondaryWeaponLoaded, NewWeaponName,
			                                   NewWeaponClass));
	}
}

bool ASquadUnit::GetHasValidScavengerComp() const
{
	return IsValid(M_ScavengerComponent);
}

bool ASquadUnit::GetHasValidRepairComp() const
{
	return IsValid(M_RepairComponent);
}

void ASquadUnit::OnSecondaryWeaponLoaded(
	const EWeaponName NewWeaponName,
	TSoftClassPtr<AInfantryWeaponMaster> NewWeaponClass)
{
	// Validate preconditions.
	if (!OnSecondaryWeapon_ValidatePreconditions())
	{
		return;
	}

	TSoftClassPtr<AInfantryWeaponMaster> OldPrimaryWeaponClass = nullptr;
	EWeaponName OldPrimaryWeaponName = EWeaponName::DEFAULT_WEAPON;

	// Transfer the primary weapon details to the secondary one.
	OnSecondaryWeapon_TransferPrimaryWeaponDetailsToSecondary(OldPrimaryWeaponClass, OldPrimaryWeaponName);

	// Destroy the old child weapon actor.
	OnSecondaryWeapon_DestroyOldWeaponActor();

	// Spawn and initialize the new weapon.
	OnSecondaryWeapon_SpawnAndInitializeNewWeapon(NewWeaponClass);
}

bool ASquadUnit::OnSecondaryWeapon_ValidatePreconditions()
{
	return GetIsValidChildWeaponActor() && GetIsValidAnimBpSquadUnit() && IsValid(RTSComponent);
}

void ASquadUnit::OnSecondaryWeapon_TransferPrimaryWeaponDetailsToSecondary(
	TSoftClassPtr<AInfantryWeaponMaster>& OutOldPrimaryWeaponClass,
	EWeaponName& OutOldPrimaryWeaponName)
{
	if (IsValid(M_InfantryWeapon))
	{
		OutOldPrimaryWeaponClass = M_InfantryWeapon->GetClass();
		if (M_InfantryWeapon->GetWeapons().Num() > 0 && IsValid(M_InfantryWeapon->GetWeapons()[0]))
		{
			OutOldPrimaryWeaponName = M_InfantryWeapon->GetWeapons()[0]->GetRawWeaponData().WeaponName;
		}
		M_InfantryWeapon->DisableWeaponSearch(true);
		if (GetIsValidSecondaryWeapon())
		{
			M_SecondaryWeapon->SetupSecondaryWeaponMesh(
				M_InfantryWeapon->GetWeaponMesh(), OutOldPrimaryWeaponName, OutOldPrimaryWeaponClass);
		}
	}
}

void ASquadUnit::OnSecondaryWeapon_DestroyOldWeaponActor() const
{
	if (IsValid(M_ChildWeaponComp->GetChildActor()))
	{
		M_ChildWeaponComp->GetChildActor()->Destroy();
	}
	M_ChildWeaponComp->SetChildActorClass(nullptr);
}

void ASquadUnit::OnSecondaryWeapon_SpawnAndInitializeNewWeapon(
	TSoftClassPtr<AInfantryWeaponMaster> NewWeaponClass)
{
	M_ChildWeaponComp->SetChildActorClass(NewWeaponClass.Get());
	M_ChildWeaponComp->CreateChildActor();
	if (not IsValid(M_ChildWeaponComp->GetChildActor()))
	{
		return;
	}
	M_InfantryWeapon = Cast<AInfantryWeaponMaster>(M_ChildWeaponComp->GetChildActor());
	if (!IsValid(M_InfantryWeapon))
	{
		RTSFunctionLibrary::ReportError("Spawned new weapon child actor but cannot cast to infantry weapon!"
			"\n squad unit: " + GetName());
		return;
	}
	M_InfantryWeapon->SetupOwner(this);
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		NetCopy_CacheWeapon();
		NetCopy_NoteWeapon();
	}
	M_InfantryWeapon->SetOwningPlayer(RTSComponent->GetOwningPlayer());
	M_InfantryWeapon->DisableWeaponSearch(true);
	ApplyCurrentCoverWeaponState();
	AnimBp_SquadUnit->SetWeaponAimOffset(M_InfantryWeapon->GetAimOffsetType());
	AnimBp_SquadUnit->PlaySwitchWeaponMontage(M_InfantryWeapon->GetAimOffsetType());
	// Bind a lambda to call OnSwitchWeaponCompleted after 1 second.
	TWeakObjectPtr<ASquadUnit> SquadUnitWeak = this;
	FTimerDelegate TimerDelSwitchWeapon;
	TimerDelSwitchWeapon.BindLambda([SquadUnitWeak]()
	{
		if (not SquadUnitWeak.IsValid())
		{
			return;
		}
		SquadUnitWeak->OnSwitchWeaponCompleted();
	});
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_TimerHandleWeaponSwitch, TimerDelSwitchWeapon, 1.f, false);
	}
}

void ASquadUnit::OnSwitchWeaponCompleted()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	bM_IsSwitchingWeapon = false;
	if (not GetIsValidWeapon())
	{
		return;
	}
	if (M_ActiveCommand == EAbilityID::IdAttack && IsValid(M_TargetActor))
	{
		M_InfantryWeapon->SetEngageSpecificTarget(M_TargetActor);
		return;
	}
	M_InfantryWeapon->SetAutoEngageTargets(true);
	if (M_ActiveCommand == EAbilityID::IdSwitchWeapon)
	{
		OnCommandComplete();
	}
}

bool ASquadUnit::GetIsWeaponSwitchAllowedToStart()
{
	if (bM_IsSwitchingWeapon)
	{
		RTSFunctionLibrary::ReportError("Squad unit was ordered to switch weapon but is still active "
			"with another switch command!!");
		return false;
	}
	return true;
}

void ASquadUnit::AttachEffectAtEquipmentMesh(UNiagaraSystem* Effect, const FName EffectSocket)
{
	if (not IsValid(Effect) || not IsValid(M_ScavengeEquipmentMesh))
	{
		return;
	}
	// attach effect on equipment at effect socket.
	UNiagaraComponent* ScavengeEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(
		Effect, M_ScavengeEquipmentMesh, EffectSocket, FVector::ZeroVector, FRotator::ZeroRotator,
		EAttachLocation::KeepRelativeOffset, true);
	if (IsValid(ScavengeEffect))
	{
		ScavengeEffect->SetAutoDestroy(true);
		M_ScavengeEquipmentEffect = ScavengeEffect;
	}
}

void ASquadUnit::OnMoveCompleted(FAIRequestID RequestID, EPathFollowingResult::Type Result)
{
	if (M_ActiveCommand == EAbilityID::IdPDMerge)
	{
		return;
	}
	if (bM_IsRedirectingMarch)
	{
		// RedirectMarch replaced this move; the march goes on towards the new end.
		return;
	}
	if (M_CoverMoveRequestID.IsValid() && RequestID.GetID() == M_CoverMoveRequestID.GetID())
	{
		OnMoveCompleted_Cover(Result);
		return;
	}
	if (M_VehicleDodgeRequestID.IsValid() && RequestID.GetID() == M_VehicleDodgeRequestID.GetID())
	{
		// Out of a vehicle's way (or cut short by a new order): no command waits for this move.
		M_VehicleDodgeRequestID = FAIRequestID::InvalidRequest;
		return;
	}
	if (M_EvasionRequestID.IsValid() && RequestID.GetID() == M_EvasionRequestID.GetID())
	{
		// Made room for a vehicle, or a new order cut that short: it must not count as his part of the squad's command.
		M_EvasionRequestID = FAIRequestID::InvalidRequest;
		if (M_ActiveCommand == EAbilityID::IdNoAbility_MoveToEvasionLocation)
		{
			M_ActiveCommand = EAbilityID::IdIdle;
		}
		return;
	}
	const bool bIsWalkingPlannedMove = M_ActiveCommand == EAbilityID::IdMove &&
		M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::None && M_PlannedMoveRequestID.IsValid();
	if (bIsWalkingPlannedMove && RequestID.GetID() != M_PlannedMoveRequestID.GetID())
	{
		return;
	}
	if (TryWalkOnAfterBrokenWalk(Result))
	{
		return;
	}
	if (Result != EPathFollowingResult::Type::Success)
	{
		ReportPathFollowingResultError(Result);
	}
	switch (M_ActiveCommand)
	{
	case EAbilityID::IdPatrol:
	case EAbilityID::IdMarch:
		OnMoveCompleted_Patrol();
		break;
	case EAbilityID::IdScavenge:
		OnMoveCompleted_Scavenge();
		break;
	case EAbilityID::IdRepair:
		OnMoveCompleted_Repair();
		break;
	case EAbilityID::IdHeal:
		OnMoveCompleted_Heal(Result);
		break;
	case EAbilityID::IdCapture:
		OnMoveCompleted_Capture();
		break;
	case EAbilityID::IdThrowGrenade:
		if (GetIsValidSquadController())
		{
			M_SquadController->OnSquadUnitArrivedAtThrowGrenadeLocation(this);
		}
		break;
	case EAbilityID::IdGrapple:
	case EAbilityID::IdAimAbility:
		break;
	case EAbilityID::IdNoAbility_MoveCloserToTarget:
		if (not M_RangeClosingRequestID.IsValid() ||
			RequestID.GetID() != M_RangeClosingRequestID.GetID())
		{
			return;
		}
		OnMoveCompleted_MoveCloserToTarget();
		break;
	case EAbilityID::IdFieldConstruction:
		break;
	case EAbilityID::IdNoAbility_MoveToEvasionLocation:
		// The walk that the evasion replaced, or an evasion that ended at once: the squad has no command to finish.
		M_ActiveCommand = EAbilityID::IdIdle;
		break;
	default:
		// In case of other commands, notify the squad controller.
		if (M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::None)
		{
			UE_LOG(
				LogRTSSquadUnitCover,
				Verbose,
				TEXT("Planned move of %s ended with %s; distance_cm=%.0f restarted=%d."),
				*GetName(),
				*UEnum::GetValueAsString(Result),
				FVector::Dist2D(GetActorLocation(), GetArrivalLocationForPlannedPosition(M_PlayerPlannedPosition)),
				M_PlannedMoveWatch.bHasRestartedFromStandstill ? 1 : 0);
		}
		ApplyPlayerPlannedFacing();
		// Before the report: the last unit's report ends the squad's command, and that would still find this
		// unit on its way to cover instead of in it.
		EnterPlannedCoverAfterWalk();
		OnCommandComplete();
	}
}

void ASquadUnit::OnMoveCompleted_Patrol()
{
	const float TimeNow = FPlatformTime::Seconds();
	if (not FMath::IsNearlyZero(M_LastPatrolMoveTimeOut) && FMath::Abs(M_LastPatrolMoveTimeOut - TimeNow) < 1)
	{
		RTSFunctionLibrary::PrintString(
			"Last patrol move timeout is very close to now, aborting patrol.");
		// Notify the squad controller that the patrol command is completed.
		if (M_ActiveCommand == EAbilityID::IdMarch)
		{
			// Completing is not terminating: undo the march here or the soldier keeps its slow step.
			RemoveMarchSpeed();
			if (GetIsValidAnimBpSquadUnit())
			{
				AnimBp_SquadUnit->StopMarchAnimation();
			}
		}
		StopMovementAndClearPath();
		OnCommandComplete();
		return;
	}
	M_LastPatrolMoveTimeOut = TimeNow;
	// Patrol and march share the back-and-forth; the active command tells which one is walking it.
	const EAbilityID PatrolAbility = M_ActiveCommand;
	if (M_PatrolState.bIsToEndPatrolActive)
	{
		MoveToAndBindOnCompleted(M_PatrolState.PatrolStartLocation, true, PatrolAbility);
	}
	else
	{
		MoveToAndBindOnCompleted(M_PatrolState.PatrolEndLocation, true, PatrolAbility);
	}
	M_PatrolState.bIsToEndPatrolActive = !M_PatrolState.bIsToEndPatrolActive;
}

void ASquadUnit::OnMoveCompleted_Scavenge()
{
	if (not GetHasValidScavengerComp())
	{
		// Notify the squad controller that the scavenging command is completed. 
		OnCommandComplete();
		return;
	}
	M_ScavengerComponent->MoveToLocationComplete();
}

void ASquadUnit::OnMoveCompleted_Repair() const
{
	if (not EnsureRepairComponentIsValid())
	{
		return;
	}
	M_RepairComponent->OnFinishedMovementForRepairAbility();
}

void ASquadUnit::OnMoveCompleted_Heal(const EPathFollowingResult::Type Result) const
{
	// Silent: the medic component is the only one that walks a unit for IdHeal.
	if (not IsValid(M_MedicComponent))
	{
		return;
	}
	M_MedicComponent->OnFinishedMovementForHeal(Result == EPathFollowingResult::Aborted);
}

void ASquadUnit::OnMoveCompleted_Capture() const
{
	if (not GetIsValidSquadController())
	{
		return;
	}
	M_SquadController->OnSquadUnitArrivedAtCaptureActor();
}

void ASquadUnit::OnMoveCompleted_MoveCloserToTarget()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// Moved closer to target, still attacking.
	RestoreCombatAbilityAfterRangeClosing();
	Debug_Weapons("Unit Finished moving closer to target", FColor::Purple);
}

void ASquadUnit::DetermineDeathVoiceLine()
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_DetermineDeathVoiceLine);
	if (not GetIsValidSelectionComponent() || not GetIsValidSpatialVoiceLinePlayer() || not GetIsValidRTSComponent())
	{
		return;
	}
	if (GetIsSelected() && GetIsValidSquadController())
	{
		M_SquadController->PlaySquadUnitLostVoiceLine();
	}
	else
	{
		SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::UnitDies, GetActorLocation(), true);
	}
}

void ASquadUnit::BeginPlay_SetupSelectionHealthCompCollision() const
{
	if (not IsValid(SelectionComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "SelectionComponent",
		                                             "ASquadUnit::SetupSelectionCompNavigation");
		return;
	}
	if (UBoxComponent* BoxComponent = SelectionComponent->GetSelectionArea())
	{
		BoxComponent->SetCollisionEnabled(ECollisionEnabled::Type::NoCollision);
		BoxComponent->SetCanEverAffectNavigation(false);
	}
	if (UDecalComponent* DecalComponent = SelectionComponent->GetSelectedDecal())
	{
		DecalComponent->SetCanEverAffectNavigation(false);
	}
	if (not IsValid(HealthComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "HealthComponent",
		                                             "ASquadUnit::SetupSelectionCompNavigation");
		return;
	}
	if (UWidgetComponent* HealthBarMesh = HealthComponent->GetHealthBarWidgetComp())
	{
		HealthBarMesh->SetCollisionEnabled(ECollisionEnabled::Type::NoCollision);
		HealthBarMesh->SetCanEverAffectNavigation(false);
	}
}

void ASquadUnit::BeginPlay_SetPhysicalMaterials() const
{
	if (not IsValid(GetMesh()) || not IsValid(PhysicalMaterialOverride))
	{
		return;
	}
	USkeletalMeshComponent* MeshComp = GetMesh();
	MeshComp->SetPhysMaterialOverride(PhysicalMaterialOverride);
}

void ASquadUnit::PostInitializeComp_DisableDecalsOnSkeletalMeshes()
{
	// Soldiers never show ground decals (impact marks, track ruts, blight) projected onto their bodies or gear.
	TArray<USkeletalMeshComponent*> SkeletalMeshComponents;
	GetComponents<USkeletalMeshComponent>(SkeletalMeshComponents);
	for (USkeletalMeshComponent* SkeletalMeshComponent : SkeletalMeshComponents)
	{
		if (IsValid(SkeletalMeshComponent))
		{
			SkeletalMeshComponent->SetReceivesDecals(false);
		}
	}
}

void ASquadUnit::OnMoveCompleted_Cover(const EPathFollowingResult::Type Result)
{
	M_CoverMoveRequestID = FAIRequestID::InvalidRequest;
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSSquadUnitCover,
			Verbose,
			TEXT("Cover movement ended for %s with %s point=%lld distance_cm=%.0f."),
			*GetName(),
			*UEnum::GetValueAsString(Result),
			M_CoverRuntimeState.AssignedCoverPoint.PointId,
			FVector::Dist2D(GetActorLocation(), M_CoverRuntimeState.AssignedCoverPoint.Location));
	}
	if (Result == EPathFollowingResult::Type::Success)
	{
		FinishCoverMovement();
		return;
	}
	ClearCoverStateInternal(false);
}

void ASquadUnit::BeginPlay_BindSelectionFunctions()
{
	if (not IsValid(SelectionComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(
			this,
			"SelectionComponent",
			"ASquadUnit::BeginPlay_BindSelectionFunctions");
		return;
	}
	if (not GetIsValidAnimBpSquadUnit())
	{
		return;
	}
	AnimBp_SquadUnit->BindSelectionFunctions(SelectionComponent);
}

void ASquadUnit::TerminateScavenging()
{
	if (IsValid(M_ScavengeEquipmentEffect))
	{
		M_ScavengeEquipmentEffect->DestroyComponent();
	}
	if (IsValid(M_ScavengeEquipmentMesh))
	{
		M_ScavengeEquipmentMesh->DestroyComponent();
	}
	M_ScavengeEquipmentMesh = nullptr;
	M_ScavengeEquipmentEffect = nullptr;
	// Re-enable weapon systems, after it was hidden by the scavenger equipment.
	if (not FRTSNetRole::GetIsConnectedClient(*this) && IsValid(M_InfantryWeapon))
	{
		M_InfantryWeapon->SetAutoEngageTargets(true);
	}
	// Reset animations
	if (GetIsValidAnimBpSquadUnit())
	{
		if (GetHasValidScavengerComp())
		{
			AnimBp_SquadUnit->StopAllMontages();
		}
	}
	// Important to do this after checking whether the squad unit was patrolling.
	if (GetHasValidScavengerComp())
	{
		M_ScavengerComponent->TerminateScavenging();
	}
	// Important to do this after the scavenging component has reset to stop the patrol flag.
	// Also unbinds the OnMoveCompleted function.
	StopMovementAndClearPath();
	M_ActiveCommand = EAbilityID::IdIdle;
}

void ASquadUnit::UnitDies(const ERTSDeathType DeathType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies);
	if (not IsUnitAlive())
	{
		return;
	}
	{
		QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_LeaveCoverAndStress);
		EndStress();
		// A soldier that dies on a cover socket stays there; leaving cover would put him back on the navmesh.
		if (M_CoverMoveGuard.bIsSnappedToCoverSocket)
		{
			NotifyCoverSocketSource(false);
		}
		M_CoverMoveGuard.bIsSnappedToCoverSocket = false;
		// The move order this cover walk stood in for is reported with the other unfinished commands below,
		// once the unit left its squad; reporting it from here would count the body as arrived.
		M_CoverApproachMove.bReplacedMoveCommandWalk = false;
		ClearCoverState();
	}
	if (IsValid(M_MedicComponent))
	{
		// Lets go of its patient, and of its part of a heal order, while the unit still belongs to its squad.
		M_MedicComponent->OnOwnerDied();
	}
	SetUnitDying();
	const bool bUseCrouchedDeathMontage = DeathType != ERTSDeathType::Scavenging &&
		UnitDies_GetShouldUseCrouchedDeathMontage();
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		NetCopy_NoteDeath(DeathType, bUseCrouchedDeathMontage);
	}
	// Check if the no vl on death flag is set, if not determine and play death voice line.
	if (DeathType != ERTSDeathType::Scavenging && not bM_NoDeathVoiceLineOnDeath)
	{
		DetermineDeathVoiceLine();
	}
	bool bIsSelected = false;
	EAbilityID UnfinishedCommand = EAbilityID::IdIdle;
	// Update selection state and take the active command off the unit.
	UnitDies_HandleSelectionAndCommand(bIsSelected, UnfinishedCommand);
	// Inform the squad controller that this unit has died, then report the command it did not finish.
	UnitDies_RemoveFromSquadController(bIsSelected, DeathType, UnfinishedCommand);
	// Notify the animation instance (unbind selection delegates etc.).
	UnitDies_NotifyAnimInstance();
	if (DeathType != ERTSDeathType::Scavenging)
	{
		// The weapon must stop participating in combat immediately; the body montage plays before ragdoll.
		UnitDies_DestroyInfantryWeapon();
	}
	else
	{
		// Scavenging death; no voice line and no physics ragdoll.
		SetActorHiddenInGame(true);
	}
	M_InfantryWeapon = nullptr;
	// Remove the unit from its AI controller.
	UnitDies_RemoveFromAIController();
	// Clean up timers, health bar, collision and deregister from the game state.
	UnitDies_CleanupComponents();
	{
		QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_OnUnitDiesBroadcast);
		OnUnitDies.Broadcast();
	}
	if (DeathType == ERTSDeathType::Scavenging)
	{
		UnitDies_ScheduleDestruction();
		return;
	}

	if (DeathType != ERTSDeathType::Kinetic)
	{
		// Fire and radiation have no impact to throw the body with; it drops as the montage ends.
		M_DeathHit = FSquadUnitDeathHit();
	}
	if (M_RagdollSettings.GetShouldSkipDeathMontage(DeathType, GetMesh()) && UnitDies_GetFitsRagdollBudget())
	{
		UnitDies_OnDeathMontageFinished();
		return;
	}
	UnitDies_StartDeathSequence(bUseCrouchedDeathMontage);
}

void ASquadUnit::UnitDies_HandleSelectionAndCommand(bool& OutIsSelected, EAbilityID& OutUnfinishedCommand)
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_HandleSelectionAndCommand);
	OutIsSelected = false;
	if (IsValid(SelectionComponent))
	{
		SelectionComponent->SetCanBeSelected(false);
		// No hostile ring under a body, whatever re-shows the decals later (settings changes, retry timers).
		SelectionComponent->SetShowHostileMarker(false);
		SelectionComponent->HideDecals();
		OutIsSelected = SelectionComponent->IsSelected();
	}
	OutUnfinishedCommand = M_ActiveCommand;
	M_ActiveCommand = EAbilityID::IdIdle;
}

void ASquadUnit::UnitDies_RemoveFromSquadController(
	bool bIsSelected,
	const ERTSDeathType DeathType,
	const EAbilityID UnfinishedCommand)
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_RemoveFromSquadController);
	if (not GetIsValidSquadController())
	{
		return;
	}

	M_SquadController->HandleWeaponSwitchOnUnitDeath(this);
	M_SquadController->UnitInSquadDied(this, bIsSelected, DeathType);
	// Silent: the last unit's death destroys its squad, which went idle instead of finishing the command.
	if (IsValid(M_SquadController))
	{
		M_SquadController->OnSquadUnitDiedBeforeCompletingCommand(UnfinishedCommand);
	}
}

void ASquadUnit::UnitDies_NotifyAnimInstance()
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_NotifyAnimInstance);
	if (not GetIsValidAnimBpSquadUnit())
	{
		return;
	}

	AnimBp_SquadUnit->UnitDies();
}

bool ASquadUnit::UnitDies_GetShouldUseCrouchedDeathMontage() const
{
	if (not GetIsValidAnimBpSquadUnit())
	{
		return false;
	}

	bool bIsTeamWeaponOperator = false;
	ESquadSubtype TeamWeaponSquadSubtype = ESquadSubtype::Squad_None;
	if (GetIsValidSquadController())
	{
		const ATeamWeaponController* TeamWeaponController = Cast<ATeamWeaponController>(M_SquadController);
		if (IsValid(TeamWeaponController))
		{
			bIsTeamWeaponOperator = TeamWeaponController->TryGetOperatorDeathMontageSubtype(
				this,
				TeamWeaponSquadSubtype);
		}
	}
	return AnimBp_SquadUnit->GetShouldUseCrouchedDeathMontage(
		bIsTeamWeaponOperator,
		TeamWeaponSquadSubtype);
}

void ASquadUnit::UnitDies_StartDeathSequence(const bool bUseCrouchedDeathMontage)
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_StartDeathSequence);
	if (not GetIsValidAnimBpSquadUnit())
	{
		UnitDies_OnDeathMontageFinished();
		return;
	}
	FOnSquadUnitDeathMontageFinished CompletionDelegate;
	CompletionDelegate.BindUObject(this, &ASquadUnit::UnitDies_OnDeathMontageFinished);
	float ExpectedDuration = 0.0f;
	if (not AnimBp_SquadUnit->PlayDeathMontage(
		bUseCrouchedDeathMontage,
		CompletionDelegate,
		ExpectedDuration))
	{
		UnitDies_OnDeathMontageFinished();
		return;
	}
	UnitDies_ScheduleDeathMontageTransition(ExpectedDuration);
}

void ASquadUnit::UnitDies_OnDeathMontageFinished()
{
	if (bM_HasCompletedDeathMontage)
	{
		return;
	}
	bM_HasCompletedDeathMontage = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_DeathTimerHandle);
	}
	if (not M_RagdollSettings.GetCanRagdoll(GetMesh()) || not UnitDies_GetFitsRagdollBudget())
	{
		// The montage ends lying down, so a battlefield corpse in a random pose can take the soldier's place.
		UnitDies_TryLeaveCorpse();
		UnitDies_EndActor();
		return;
	}
	const FVector InheritedVelocity = GetVelocity();
	UnitDies_ReleaseBodyForRagdoll();
	UnitDies_SetCountsAsSimulatingRagdoll(true);
	// A run-over soldier already got the crush blood; the regular death effects would put bullet blood on top.
	M_RagdollSettings.StartRagdoll(this, GetMesh(), AnimBp_SquadUnit, M_DeathHit, InheritedVelocity,
	                               not bM_WasRunOver);
	UnitDies_ScheduleCorpseSink();
}

bool ASquadUnit::UnitDies_GetFitsRagdollBudget() const
{
	const UWorld* World = GetWorld();
	const URTSRagdollSubsystem* RagdollSubsystem = IsValid(World) ? World->GetSubsystem<URTSRagdollSubsystem>() : nullptr;
	return not IsValid(RagdollSubsystem) || RagdollSubsystem->GetCanStartRagdoll();
}

void ASquadUnit::UnitDies_SetCountsAsSimulatingRagdoll(const bool bCounts)
{
	if (bM_CountsAsSimulatingRagdoll == bCounts)
	{
		return;
	}
	bM_CountsAsSimulatingRagdoll = bCounts;
	const UWorld* World = GetWorld();
	URTSRagdollSubsystem* RagdollSubsystem = IsValid(World) ? World->GetSubsystem<URTSRagdollSubsystem>() : nullptr;
	if (not IsValid(RagdollSubsystem))
	{
		return;
	}
	bCounts ? RagdollSubsystem->NotifySoldierRagdollStarted() : RagdollSubsystem->NotifySoldierRagdollEnded();
}

void ASquadUnit::UnitDies_ReleaseBodyForRagdoll()
{
	if (GetIsValidOptimizationComp())
	{
		// Its timer would otherwise un-pause the animation or stop the mesh from ticking mid-fall.
		M_OptimizationComp->SetOptimizationEnabled(false);
	}
	if (UCharacterMovementComponent* UnitMovement = GetCharacterMovement())
	{
		UnitMovement->StopMovementImmediately();
		UnitMovement->DisableMovement();
	}
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ASquadUnit::UnitDies_ScheduleCorpseSink()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(
		M_DeathTimerHandle,
		this,
		&ASquadUnit::UnitDies_StartCorpseSink,
		FMath::Max(M_RagdollSettings.TimeTillDeath, KINDA_SMALL_NUMBER),
		false);
}

void ASquadUnit::UnitDies_StartCorpseSink()
{
	UWorld* World = GetWorld();
	M_RagdollSettings.FreezeCorpse(GetMesh());
	UnitDies_SetCountsAsSimulatingRagdoll(false);
	// A battlefield corpse takes the body's place, so the soldier can go at once.
	if (not IsValid(World) || M_RagdollSettings.CorpseSinkSeconds <= KINDA_SMALL_NUMBER || UnitDies_TryLeaveCorpse())
	{
		UnitDies_EndActor();
		return;
	}
	M_CorpseSinkSecondsLeft = M_RagdollSettings.CorpseSinkSeconds;
	World->GetTimerManager().SetTimer(
		M_DeathTimerHandle,
		this,
		&ASquadUnit::UnitDies_TickCorpseSink,
		SquadUnitDeathStatics::CorpseSinkInterval,
		true);
}

bool ASquadUnit::UnitDies_TryLeaveCorpse() const
{
	const UWorld* World = GetWorld();
	URTSCorpseSubsystem* Corpses = IsValid(World) ? World->GetSubsystem<URTSCorpseSubsystem>() : nullptr;
	const USkeletalMeshComponent* MeshComponent = GetMesh();
	if (not GetIsHumanSoldier() || not IsValid(Corpses) || not IsValid(MeshComponent))
	{
		return false;
	}
	FRTSCorpseRequest Request;
	Request.SourceMesh = MeshComponent->GetSkeletalMeshAsset();
	Request.Materials = MeshComponent->GetMaterials();
	Request.Pelvis = URTSCorpseSubsystem::GetPelvisTransform(MeshComponent);
	Request.bMatchPelvis = URTSCorpseSubsystem::GetHasPelvisBody(MeshComponent);
	return Corpses->TryAddCorpse(Request);
}

void ASquadUnit::UnitDies_TickCorpseSink()
{
	M_CorpseSinkSecondsLeft -= SquadUnitDeathStatics::CorpseSinkInterval;
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (M_CorpseSinkSecondsLeft <= 0.f || not IsValid(MeshComponent))
	{
		UnitDies_EndActor();
		return;
	}
	const float SinkPerTick = M_RagdollSettings.CorpseSinkDepthCm * SquadUnitDeathStatics::CorpseSinkInterval
		/ M_RagdollSettings.CorpseSinkSeconds;
	MeshComponent->AddWorldOffset(FVector(0.f, 0.f, -SinkPerTick));
}

void ASquadUnit::UnitDies_ScheduleDeathMontageTransition(const float MontageDuration)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		UnitDies_OnDeathMontageFinished();
		return;
	}
	constexpr float DeathMontageCompletionFraction = 0.95f;
	const float TransitionDelay = FMath::Max(
		MontageDuration * DeathMontageCompletionFraction,
		KINDA_SMALL_NUMBER);
	World->GetTimerManager().SetTimer(
		M_DeathTimerHandle,
		this,
		&ASquadUnit::UnitDies_OnDeathMontageFinished,
		TransitionDelay,
		false);
}

void ASquadUnit::UnitDies_DestroyInfantryWeapon()
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_DestroyInfantryWeapon);
	if (IsValid(M_InfantryWeapon))
	{
		M_InfantryWeapon->DisableAllWeapons();
		M_InfantryWeapon->Destroy();
	}
	M_InfantryWeapon = nullptr;
}

void ASquadUnit::UnitDies_RemoveFromAIController()
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_RemoveFromAIController);
	if (IsValid(M_AISquadUnit))
	{
		// The walk the controller aborts on its way out belongs to a command this unit no longer carries out.
		M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
		if (IsValid(M_AISquadUnit->GetBrainComponent()))
		{
			M_AISquadUnit->GetBrainComponent()->StopLogic("Unit Died");
		}
		M_AISquadUnit->UnPossess();
		M_AISquadUnit->Destroy();
	}
}

void ASquadUnit::UnitDies_CleanupComponents()
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_CleanupComponents);
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TimerHandleWeaponSwitch);
		World->GetTimerManager().ClearTimer(M_DeathTimerHandle);
		World->GetTimerManager().ClearTimer(M_SpawnSelectionTimerHandle);
	}
	if (IsValid(HealthComponent))
	{
		QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_HideHealthBar);
		HealthComponent->MakeHealthBarInvisible();
	}
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		if (not M_RagdollSettings.bIsRagdollActive)
		{
			QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_DisableMeshCollision);
			MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	if (IsValid(RTSComponent))
	{
		QUICK_SCOPE_CYCLE_COUNTER(STAT_SquadUnit_UnitDies_DeregisterFromGameState);
		RTSComponent->DeregisterFromGameState();
	}
}

void ASquadUnit::UnitDies_ScheduleDestruction()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float ClampedTimeTillDeath = FMath::Max(M_RagdollSettings.TimeTillDeath, 0.0f);
	if (ClampedTimeTillDeath <= KINDA_SMALL_NUMBER)
	{
		UnitDies_EndActor();
		return;
	}
	FTimerDelegate DeathDelegate;
	TWeakObjectPtr<ASquadUnit> SquadUnitWeak = this;
	DeathDelegate.BindLambda([SquadUnitWeak]()
	{
		if (not SquadUnitWeak.IsValid())
		{
			return;
		}
		ASquadUnit* SquadUnit = SquadUnitWeak.Get();
		SquadUnit->UnitDies_EndActor();
	});
	World->GetTimerManager().SetTimer(M_DeathTimerHandle, DeathDelegate, ClampedTimeTillDeath, false);
}

void ASquadUnit::StopMovementAndClearPath()
{
	// Stopping the controller also ends a cover move, whose completion callback is unbound below.
	if (M_CoverRuntimeState.State == ESquadUnitCoverState::MovingToCover)
	{
		ClearCoverStateInternal(false);
	}
	if (GetIsValidAISquadUnit())
	{
		M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
		M_CurrentPath.Reset();
		M_AISquadUnit->StopMovement();
	}
}

void ASquadUnit::PrepareForRangeClosingMovement(const EAbilityID MovementAbility)
{
	if (MovementAbility != EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		return;
	}
	EAbilityID CombatAbility = M_ActiveCommand;
	if (GetIsValidSquadController())
	{
		const UCommandData* const CommandData = M_SquadController->GetIsValidCommandData();
		if (IsValid(CommandData))
		{
			const EAbilityID SquadCombatAbility = CommandData->GetCurrentlyActiveCommandType();
			if (SquadCombatAbility == EAbilityID::IdAttack || SquadCombatAbility == EAbilityID::IdAttackGround)
			{
				CombatAbility = SquadCombatAbility;
			}
		}
	}
	if (CombatAbility == EAbilityID::IdAttack || CombatAbility == EAbilityID::IdAttackGround)
	{
		M_CombatAbilityBeforeRangeClosing = CombatAbility;
	}
}

void ASquadUnit::RestoreCombatAbilityAfterRangeClosing()
{
	M_ActiveCommand = M_CombatAbilityBeforeRangeClosing == EAbilityID::IdAttackGround
		                  ? EAbilityID::IdAttackGround
		                  : EAbilityID::IdAttack;
	M_RangeClosingRequestID = FAIRequestID::InvalidRequest;
}

void ASquadUnit::Debug_Weapons(const FString& DebugMessage, const FColor Color)
{
	if constexpr (DeveloperSettings::Debugging::GSquadUnit_Weapons_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Sq Unit: " + DebugMessage, Color);
	}
}

void ASquadUnit::OnDataLoaded_InitExperienceWorth()
{
	if (not GetIsValidSquadController())
	{
		return;
	}
	M_ExperienceWorth = M_SquadController->GetExperienceWorth();
	if (M_ExperienceWorth <= 0)
	{
		RTSFunctionLibrary::ReportError("When attempting to derive the experience worth from the squad controller"
			"an invalid value was provided by it. "
			"\n For Squad unit: " + GetName() +
			"\n Experience value: " + FString::FromInt(M_ExperienceWorth));
	}
}

void ASquadUnit::OnMoveToSelfPathFindingFailed(const EPathFollowingRequestResult::Type RequestResult,
                                               const FVector& MoveToLocation, const EAbilityID MoveContext)
{
	const FString AIControllerName = IsValid(M_AISquadUnit) ? M_AISquadUnit->GetName() : "Invalid AI Controller";
	FString BaseMessage = "Move to self path finding failed for unit: " + GetName() +
		"\n AI Controller: " + AIControllerName +
		"\n Unit Location: " + GetActorLocation().ToString() +
		"\n Move Location: " + MoveToLocation.ToString() +
		"\n Ability: " + UEnum::GetValueAsString(MoveContext) +
		"\n Request Result: " + UEnum::GetValueAsString(RequestResult);

	RTSFunctionLibrary::ReportError(BaseMessage);
	if (MoveContext == EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		RestoreCombatAbilityAfterRangeClosing();
	}
	if (MoveContext == EAbilityID::IdRetreat)
	{
		ReportUnstartedMoveNextTick(MoveContext);
	}
	if (MoveContext == EAbilityID::IdMove)
	{
		RetryUnstartedMoveSoon(MoveToLocation);
	}
}

void ASquadUnit::ReportUnstartedMoveNextTick(const EAbilityID MoveContext)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, MoveContext]()
	{
		// A newer order, a walk that did start after all, or death took over in the meantime.
		if (not IsUnitAlive() || M_ActiveCommand != MoveContext || GetIsPathFollowingActive()
			|| M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::None)
		{
			return;
		}
		OnCommandComplete();
	}));
}

void ASquadUnit::OnMoveToActorRequestFailed(const AActor* TargetActor, const EAbilityID AbilityToMoveFor,
                                            const bool bFailedBeforeMakingRequest,
                                            const EPathFollowingRequestResult::Type
                                            RequestResult)
{
	const FString ActorName = IsValid(TargetActor) ? TargetActor->GetName() : "Invalid Actor";
	const FString AIControllerName = IsValid(M_AISquadUnit) ? M_AISquadUnit->GetName() : "Invalid AI Controller";
	FString BaseMessage = "Move to actor request failed for unit: " + GetName() +
		"\n AI Controller: " + AIControllerName +
		"\n Target Actor: " + ActorName +
		"\n Ability: " + UEnum::GetValueAsString(AbilityToMoveFor) +
		"\n Request Result: " + UEnum::GetValueAsString(RequestResult);
	// todo actions to take on failure.
	if (bFailedBeforeMakingRequest)
	{
		BaseMessage += "\n Failed before making request. likely no valid actor";
	}
	else
	{
		switch (RequestResult)
		{
		case EPathFollowingRequestResult::Failed:
			break;
		case EPathFollowingRequestResult::AlreadyAtGoal:
			if (AbilityToMoveFor == EAbilityID::IdRepair && IsValid(M_RepairComponent))
			{
				BaseMessage += "\n Signaling to repair component to finished movement to repair object";
				RTSFunctionLibrary::ReportError(BaseMessage);
				M_RepairComponent->OnFinishedMovementForRepairAbility();
			}
			break;
		case EPathFollowingRequestResult::RequestSuccessful:
			break;
		}
	}
	RTSFunctionLibrary::ReportError(BaseMessage);
}

FAIMoveRequest ASquadUnit::CreateMoveToActorRequest(AActor* GoalActor, const float AcceptanceRadius,
                                                    const bool bAllowPartialPathFinding)
{
	FAIMoveRequest MoveRequest;
	MoveRequest.SetGoalActor(GoalActor);
	MoveRequest.SetAcceptanceRadius(AcceptanceRadius);
	MoveRequest.SetUsePathfinding(true);
	MoveRequest.SetAllowPartialPath(bAllowPartialPathFinding);
	MoveRequest.SetCanStrafe(false);
	// UE auto fails movement if not on NavMesh, we want to prevent this when we do partial path finding.
	MoveRequest.SetRequireNavigableEndLocation(not bAllowPartialPathFinding);
	// Let the partial path handle the end location.
	MoveRequest.SetProjectGoalLocation(true);
	return MoveRequest;
}

void ASquadUnit::OnScavengeStart(UStaticMesh* ScavengeEquipment, const FName ScavengeSocketName,
                                 float TotalScavengeTime,
                                 const TObjectPtr<AScavengeableObject>
                                 & ScaveObj, const TObjectPtr<UNiagaraSystem>& Effect, const FName EffectSocket)
{
	if (not IsValid(ScaveObj))
	{
		RTSFunctionLibrary::ReportError("Scav object is not valid in OnScavengeStart."
			"\n squad unit: " + GetName());
		return;
	}
	if constexpr (DeveloperSettings::Debugging::GScavenging_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Start scavenging on unit: " + GetName(), FColor::Blue);
	}
	// Attach equipment mesh to primary mesh and attach effect to this equipment.
	OnScavengeStart_SetupScavengeEquipmentMesh(ScavengeEquipment, ScavengeSocketName, Effect, EffectSocket);
	if (GetIsValidWeapon())
	{
		M_InfantryWeapon->DisableWeaponSearch(true, true);
	}
	const FRotator LookAt = UKismetMathLibrary::FindLookAtRotation(GetActorLocation(), ScaveObj->GetActorLocation());
	SetActorRotation(LookAt);
	// create the equipment mesh if valid and attach at socket name to the mesh of the unit.
	// Start timer on scav comp, if already done this will do nothing (done by other squad unit)
	ScaveObj->StartScavengeTimer(GetSquadControllerChecked(), TotalScavengeTime);
	if (not GetIsValidAnimBpSquadUnit())
	{
		return;
	}

	AnimBp_SquadUnit->PlayWeldingMontage();
}

void ASquadUnit::OnScavengeStart_SetupScavengeEquipmentMesh(UStaticMesh* ScavengeEquipment,
                                                            const FName& ScavengeSocketName,
                                                            const TObjectPtr<UNiagaraSystem>& Effect,
                                                            const FName& EffectSocketName)
{
	if (not IsValid(ScavengeEquipment))
	{
		RTSFunctionLibrary::ReportError("No valid equipment mesh provided for the scavenging process."
			"\n see squad unit: " + GetName() +
			"\n At Function: ASquadUnit::OnScavengeStart_SetupScavengeEquipementMesh");
		return;
	}
	UStaticMeshComponent* ScavengeMesh = NewObject<UStaticMeshComponent>(this);
	ScavengeMesh->SetStaticMesh(ScavengeEquipment);
	ScavengeMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetIncludingScale,
	                                ScavengeSocketName);
	ScavengeMesh->RegisterComponent();
	ScavengeMesh->SetCollisionEnabled(ECollisionEnabled::Type::NoCollision);
	ScavengeMesh->SetCanEverAffectNavigation(false);
	M_ScavengeEquipmentMesh = ScavengeMesh;
	if (M_ScavengeEquipmentMesh)
	{
		AttachEffectAtEquipmentMesh(Effect, EffectSocketName);
	}
}

void ASquadUnit::OnCommandComplete()
{
	if (GetIsValidSquadController())
	{
		const bool bCounts = M_MoveReport.NoteReport(M_ActiveCommand, M_SquadController->GetActiveCommandID());
		UE_LOG(LogRTSSquadUnitCover, Verbose, TEXT("RTS_COMMAND_REPORT unit=%s squad=%s command=%s squad_command=%s second=%d"),
		       *GetName(), *GetNameSafe(M_SquadController), *UEnum::GetValueAsString(M_ActiveCommand),
		       *UEnum::GetValueAsString(M_SquadController->GetActiveCommandID()), bCounts ? 0 : 1);
		if (not bCounts)
		{
			return;
		}
		// Notify the squad controller that this unit has completed its command.
		M_SquadController->OnSquadUnitCommandComplete(M_ActiveCommand);
		M_ActiveCommand = EAbilityID::IdIdle;
	}
}

void ASquadUnit::ReportPathFollowingResultError(const EPathFollowingResult::Type Result) const
{
	switch (Result)
	{
	case EPathFollowingResult::Success:
		return;
	case EPathFollowingResult::Blocked:
		RTSFunctionLibrary::PrintString("Path following result is blocked."
			"\n squad unit: " + GetName());
		return;
	case EPathFollowingResult::OffPath:
		RTSFunctionLibrary::PrintString("path following result is Off path."
			"\n squad unit: " + GetName());
		return;
	case EPathFollowingResult::Aborted:
		RTSFunctionLibrary::PrintString("path following result is Aborted."
			"\n squad unit: " + GetName());
		return;
	case EPathFollowingResult::Invalid:
		RTSFunctionLibrary::PrintString("path following result is Invalid."
			"\n squad unit: " + GetName() + " at: " + GetActorLocation().ToCompactString());
	}
}

void ASquadUnit::BeginPlay_SetupChildActorWeaponComp()
{
	// Find child actor component that contains the infantry weapon.
	TArray<UChildActorComponent*> ChildActorComponents;
	GetComponents<UChildActorComponent>(ChildActorComponents);
	for (UChildActorComponent* ChildActorComponent : ChildActorComponents)
	{
		if (not IsValid(ChildActorComponent))
		{
			continue;
		}
		UClass* ChildActorClass = ChildActorComponent->GetChildActorClass();
		if (not IsValid(ChildActorClass))
		{
			continue;
		}
		if (ChildActorClass->IsChildOf(AInfantryWeaponMaster::StaticClass()))
		{
			SetupWeapon(Cast<AInfantryWeaponMaster>(ChildActorComponent->GetChildActor()));
			if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
			{
				NetCopy_CacheWeapon();
			}
			M_ChildWeaponComp = ChildActorComponent;
			break;
		}
	}
	if (!IsValid(M_ChildWeaponComp))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "M_ChildWeaponComp", "ASquadUnit::BeginPlay");
	}
}

void ASquadUnit::UpdateAnimationStateFromVelocity()
{
	if (bM_IsHostDrivenPuppet && NetCopy_IsSeated() && FRTSNetRole::GetIsConnectedClient(*this))
	{
		// A last in-flight keyframe must not move the attached body off the socket.
		NetCopy_UpdateSeat();
	}
	// Silent: a unit whose animation instance is not set up yet has nothing to update.
	if (not IsValid(AnimBp_SquadUnit))
	{
		return;
	}
	AnimBp_SquadUnit->UpdateAnimState(GetVelocity());
}

bool ASquadUnit::EnsureRepairComponentIsValid() const
{
	if (not IsValid(M_RepairComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "M_RepairComponent",
		                                             "ASquadUnit::EnsureRepairComponentIsValid");
		return false;
	}
	return true;
}

void ASquadUnit::OnSquadUnitSpawned_SetEnabled(const float TimeNotSelectable, const FVector& SquadUnitLocation)
{
	// Placed before it shows or collides, wherever it waited: a soldier used to show (and overlap mission triggers) at
	// its holding spot for the whole delay before it moved, and trained soldiers waited at the world origin.
	CancelPendingSpawnPlacement();
	SetActorLocation(SquadUnitLocation, false, nullptr, ETeleportType::TeleportPhysics);
	ReleaseMovementHeldForTraining();
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	if (FMath::IsNearlyZero(TimeNotSelectable) || TimeNotSelectable <= 0.f)
	{
		SetSelectableAfterSpawn();
		return;
	}
	TWeakObjectPtr<ASquadUnit> WeakThis(this);
	auto SetSelectableAfterDelay = [WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->SetSelectableAfterSpawn();
	};
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_SpawnSelectionTimerHandle, SetSelectableAfterDelay, TimeNotSelectable,
		                                  false);
	}
}

void ASquadUnit::SetSelectableAfterSpawn() const
{
	if (IsValid(SelectionComponent))
	{
		SelectionComponent->SetCanBeSelected(true);
	}
}

void ASquadUnit::FellOutOfWorld(const UDamageType& DamageType)
{
	if (not IsUnitAlive())
	{
		// A corpse: its squad let go of it when it died, the engine's removal is fine.
		Super::FellOutOfWorld(DamageType);
		return;
	}
	const FVector FallLocation = GetActorLocation();
	if (M_FellOutOfWorldRecoveries < SquadUnitGroundRecovery::MaxFellOutOfWorldRecoveries
		&& FRTSUnitGroundRecovery::TryPlaceBackOnGround(*this, GetSoldierGroundRecoveryOriginHeight(*this)))
	{
		++M_FellOutOfWorldRecoveries;
		if (UCharacterMovementComponent* CharacterMovementComponent = GetCharacterMovement())
		{
			CharacterMovementComponent->StopMovementImmediately();
			CharacterMovementComponent->SetMovementMode(MOVE_Walking);
		}
		// It walked over the map border: the path it was on leads there again, so that path ends here.
		const UWorld* World = GetWorld();
		const bool bFellOverBorder = IsValid(World)
			&& not FRTSUnitGroundRecovery::GetIsInsideLandscapeBorder(*World, FallLocation);
		if (bFellOverBorder && GetIsValidAISquadUnit())
		{
			M_AISquadUnit->StopMovement();
		}
		UE_LOG(LogTemp, Warning, TEXT("RTS_FELL_OUT_OF_WORLD %s put back on the ground at %s (recovery %d)"),
		       *GetName(), *GetActorLocation().ToCompactString(), M_FellOutOfWorldRecoveries);
		return;
	}
	// A client decides no death: its copy stays where it is until the host's death or position arrives. No more
	// recoveries either: one that failed would be tried again on every frame.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		M_FellOutOfWorldRecoveries = SquadUnitGroundRecovery::MaxFellOutOfWorldRecoveries;
		return;
	}
	// Nowhere to stand, or it keeps falling: it dies the normal way so its squad lets go of it.
	UE_LOG(LogTemp, Warning, TEXT("RTS_FELL_OUT_OF_WORLD %s has no ground to return to; it dies"), *GetName());
	TakeFatalDamage();
}
