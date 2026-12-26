// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ASquadUnit for a soldier who gets no path for a move order: he tries again, is put beside his squad, and as the
// last way out reports the order as done. See Docs/Units/Squads/SquadUnstartedMove.md.

#include "SquadUnitUnstartedMove.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AISquadUnit/AISquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlaceNearMates.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSUnstartedMove, Log, All);

namespace SquadUnitUnstartedMovePrivate
{
	/** A crew at its gun is placed by the gun; one who is left behind by it is like any other soldier. */
	bool GetIsAtHisGun(const ASquadUnit& Soldier, const ASquadController* const Squad)
	{
		const ATeamWeaponController* const Gun = Cast<ATeamWeaponController>(Squad);
		return IsValid(Gun) && Gun->GetIsAtGun(Soldier);
	}
}

void FSquadUnstartedMove::Begin(const FVector& NewGoal, const FVector& StandsAt)
{
	constexpr double SameSpotCm = 100.0;
	const bool bIsSameSpot = FVector::DistSquared(StandsAt, M_TriedFrom) < FMath::Square(SameSpotCm);
	M_FailedTries = bIsSameSpot ? FMath::Min(M_FailedTries, TriesOnTheSpot - 1) : 0;
	M_TriedFrom = StandsAt;
	Goal = NewGoal;
	bM_WasPlaced = false;
}

ESquadUnstartedMoveStep FSquadUnstartedMove::NoteFailedTry()
{
	++M_FailedTries;
	if (M_FailedTries < TriesOnTheSpot)
	{
		return ESquadUnstartedMoveStep::TryAgain;
	}
	return M_FailedTries == TriesOnTheSpot ? ESquadUnstartedMoveStep::PlaceNearMates : ESquadUnstartedMoveStep::ReportDone;
}

FAIMoveRequest ASquadUnit::MakeSoldierMoveRequest(const FVector& Goal) const
{
	FAIMoveRequest MoveRequest(Goal);
	FRTSNavigationHelpers::ConfigureMoveRequestForPartialPathFinding(MoveRequest);
	MoveRequest.SetAcceptanceRadius(DeveloperSettings::GamePlay::Navigation::SquadUnitAcceptanceRadius);
	MoveRequest.SetReachTestIncludesAgentRadius(true);
	MoveRequest.SetCanStrafe(false);
	MoveRequest.SetNavigationFilter(M_AISquadUnit->GetDefaultNavigationFilterClass());
	return MoveRequest;
}

void ASquadUnit::RetryUnstartedMoveSoon(const FVector& MoveToLocation)
{
	M_UnstartedMove.Begin(MoveToLocation, GetActorLocation());
	StartUnstartedMoveTimer();
}

void ASquadUnit::StartUnstartedMoveTimer()
{
	constexpr float RetrySeconds = 1.f;
	constexpr bool bRepeats = true;
	GetWorldTimerManager().SetTimer(M_UnstartedMoveTimer, this, &ASquadUnit::RetryUnstartedMove, RetrySeconds, bRepeats);
}

bool ASquadUnit::GetStillWaitsForPath()
{
	// A newer order, a walk that did start after all, or death took over in the meantime. A planned move tries by itself.
	return IsUnitAlive() && M_ActiveCommand == EAbilityID::IdMove && not GetIsPathFollowingActive()
		&& M_PlayerPlannedPosition.Type == ESquadPlannedPositionType::None && GetAttachParentActor() == nullptr
		&& GetIsValidAISquadUnit();
}

void ASquadUnit::RetryUnstartedMove()
{
	if (not GetStillWaitsForPath())
	{
		GetWorldTimerManager().ClearTimer(M_UnstartedMoveTimer);
		return;
	}
	if (GetIsSuppressed())
	{
		// He lies down and may not walk now; that is no lack of a path.
		return;
	}
	const FAIMoveRequest MoveRequest = MakeSoldierMoveRequest(M_UnstartedMove.Goal);
	bool bWalks = StartPlannedMoveFromNearestNavigableLocation(MoveRequest);
	const ESquadUnstartedMoveStep Step = bWalks ? ESquadUnstartedMoveStep::TryAgain : M_UnstartedMove.NoteFailedTry();
	if (Step == ESquadUnstartedMoveStep::PlaceNearMates)
	{
		bWalks = TryStartMoveNearMates(MoveRequest);
	}
	if (bWalks)
	{
		GetWorldTimerManager().ClearTimer(M_UnstartedMoveTimer);
		M_AISquadUnit->ReceiveMoveCompleted.AddUniqueDynamic(this, &ASquadUnit::OnMoveCompleted);
		return;
	}
	if (Step != ESquadUnstartedMoveStep::ReportDone)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(M_UnstartedMoveTimer);
	UE_LOG(LogRTSUnstartedMove, Display, TEXT("RTS_UNSTARTED_MOVE %s stays at %s: no path to %s, order reported as done"), *GetName(),
	       *GetActorLocation().ToCompactString(), *M_UnstartedMove.Goal.ToCompactString());
	OnCommandComplete();
}

bool ASquadUnit::GetMayBePlacedNearMates()
{
	const UCharacterMovementComponent* const Movement = GetCharacterMovement();
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || not GetIsValidSquadController() || not IsValid(Movement))
	{
		return false;
	}
	// Falling, held for training, on a parachute, in a vehicle, at a gun: something else decides where he is.
	const bool bIsPlacedByOthers = not Movement->IsMovingOnGround() || bM_IsInParachuteDrop || M_SquadController->GetIsInParachuteDrop()
		|| GetIsSquadInsideCargo() || GetAttachParentActor() != nullptr || GetOperatedEmplacement() != nullptr
		|| SquadUnitUnstartedMovePrivate::GetIsAtHisGun(*this, M_SquadController);
	return not bIsPlacedByOthers;
}

FNavPathSharedPtr ASquadUnit::FindPathFrom(const FVector& Feet, const FAIMoveRequest& MoveRequest) const
{
	FPathFindingQuery PathQuery;
	FNavPathSharedPtr Path;
	if (M_AISquadUnit->BuildPathfindingQuery(MoveRequest, Feet, PathQuery))
	{
		M_AISquadUnit->FindPathForMoveRequest(MoveRequest, PathQuery, Path);
	}
	return Path;
}

bool ASquadUnit::TryStartMoveNearMates(const FAIMoveRequest& MoveRequest)
{
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* const NavData = IsValid(Navigation)
		? Navigation->GetNavDataForProps(GetNavAgentPropertiesRef(), GetActorLocation()) : nullptr;
	if (NavData == nullptr || M_UnstartedMove.GetWasPlaced() || not GetMayBePlacedNearMates())
	{
		return false;
	}
	const FSharedConstNavQueryFilter Filter = UNavigationQueryFilter::GetQueryFilter(*NavData, M_AISquadUnit,
	                                                                                 MoveRequest.GetNavigationFilter());
	FSquadUnitPlaceNearMates Places(*this, M_SquadController->GetSquadUnitsForNetRoster(), *Navigation, *NavData, Filter);
	// Asked before he moves, so nobody jumps for an order that has no path from there either.
	FNavPathSharedPtr Path;
	const auto CanStartFrom = [this, &MoveRequest, &Path](const FVector& Place, const bool bWholeWay)
	{
		Path = FindPathFrom(Place, MoveRequest);
		return Path.IsValid() && Path->IsValid() && not (bWholeWay && Path->IsPartial());
	};
	FVector Feet;
	FString Reason;
	if (not Places.Find(CanStartFrom, Feet, Reason))
	{
		return false;
	}
	PlaceNearMates(Feet, Reason);
	M_UnstartedMove.NotePlaced();
	return M_AISquadUnit->RequestMove(MoveRequest, Path).IsValid();
}

bool ASquadUnit::GetStandsOnNavmesh() const
{
	// Close enough that no wall fits between him and the walkable ground.
	const FVector Extent(50.0, 50.0, 200.0);
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Ground;
	return IsValid(Navigation) && Navigation->ProjectPointToNavigation(GetActorLocation(), Ground, Extent, &GetNavAgentPropertiesRef());
}

bool ASquadUnit::TryWalkOnAfterBrokenWalk(const EPathFollowingResult::Type Result)
{
	if (M_ActiveCommand != EAbilityID::IdMove || not GetIsValidAISquadUnit() || not IsUnitAlive())
	{
		return false;
	}
	if (Result == EPathFollowingResult::Blocked)
	{
		return not GetStandsOnNavmesh() && TryStartActiveMoveNearMates();
	}
	return Result == EPathFollowingResult::Aborted && M_AISquadUnit->GetHasLostPath() && TryWalkOnAfterLostPath();
}

bool ASquadUnit::TryWalkOnAfterLostPath()
{
	if (GetIsValidSquadController() && SquadUnitUnstartedMovePrivate::GetIsAtHisGun(*this, M_SquadController))
	{
		return false;
	}
	const ESquadUnstartedMoveStep Step = M_UnstartedMove.NoteFailedTry();
	UE_LOG(LogRTSUnstartedMove, Display, TEXT("RTS_UNSTARTED_MOVE %s lost its path at %s, on_navmesh=%d step=%d"), *GetName(),
	       *GetActorLocation().ToCompactString(), GetStandsOnNavmesh() ? 1 : 0, static_cast<int32>(Step));
	if (Step != ESquadUnstartedMoveStep::TryAgain)
	{
		return Step == ESquadUnstartedMoveStep::PlaceNearMates && TryStartActiveMoveNearMates();
	}
	if (M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::None)
	{
		StartPlannedMoveRetries();
		return true;
	}
	StartUnstartedMoveTimer();
	return true;
}

bool ASquadUnit::TryStartActiveMoveNearMates()
{
	return M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::None
		? TryStartPlannedMoveNearMates() : TryStartMoveNearMates(MakeSoldierMoveRequest(M_UnstartedMove.Goal));
}

void ASquadUnit::PlaceNearMates(const FVector& Feet, const FString& Reason)
{
	UCharacterMovementComponent* const Movement = GetCharacterMovement();
	const FVector From = GetActorLocation();
	const FVector To = Feet + FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Movement->StopMovementImmediately();
	SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
	Movement->SetMovementMode(MOVE_Walking);
	Movement->bForceNextFloorCheck = true;
	++M_TimesPlacedNearMates;
	constexpr double CmPerMetre = 100.0;
	UE_LOG(LogRTSUnstartedMove, Display, TEXT("RTS_UNSTARTED_MOVE %s of %s placed from %s to %s, %.1f m, %s: no path from where it stood"),
	       *GetName(), *GetNameSafe(M_SquadController), *From.ToCompactString(), *To.ToCompactString(),
	       FVector::Dist(From, To) / CmPerMetre, *Reason);
}

bool ASquadUnit::TryStartPlannedMoveNearMates()
{
	const FVector Arrival = GetArrivalLocationForPlannedPosition(M_PlayerPlannedPosition);
	// One who is there already only waits for his report.
	constexpr double IsThereCm = 200.0;
	if (FVector::Dist2D(GetActorLocation(), Arrival) < IsThereCm || not GetIsValidAISquadUnit()
		|| not TryStartMoveNearMates(MakeSoldierMoveRequest(Arrival)))
	{
		return false;
	}
	M_PlannedMoveRequestID = M_AISquadUnit->GetCurrentMoveRequestID();
	M_AISquadUnit->ReceiveMoveCompleted.AddUniqueDynamic(this, &ASquadUnit::OnMoveCompleted);
	return true;
}
