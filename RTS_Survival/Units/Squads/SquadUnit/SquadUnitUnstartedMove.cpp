// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ASquadUnit for a soldier who gets no path for a move order: he tries again, is put beside his squad, and as the
// last way out reports the order as done. See Docs/Units/Squads/SquadUnstartedMove.md.

#include "SquadUnitUnstartedMove.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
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
	M_FloorTries = 0;
	M_NoNearerSince = -1.0;
	M_HeldUpAt = FVector(MAX_dbl);
	bM_WasPlaced = false;
}

bool FSquadUnstartedMove::NoteHeldUpAt(const FVector& Feet)
{
	constexpr double SameSpotCm = 60.0;
	const bool bIsSameSpot = FVector::DistSquared(Feet, M_HeldUpAt) < FMath::Square(SameSpotCm);
	M_HeldUpAt = Feet;
	return bIsSameSpot;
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

bool FSquadUnstartedMove::NoteOtherFloorThanPath(const FVector& Feet, const FVector& NextPoint, const double NowSeconds)
{
	constexpr double TooLongSeconds = 2.0;
	constexpr double NearerCm = 50.0;
	const double Distance = FVector::Dist2D(Feet, NextPoint);
	const bool bIsNewPoint = M_NoNearerSince < 0.0 || not NextPoint.Equals(M_PointOnOtherFloor, 1.0);
	if (bIsNewPoint || Distance < M_NearestToPoint - NearerCm)
	{
		M_PointOnOtherFloor = NextPoint;
		M_NearestToPoint = Distance;
		M_NoNearerSince = NowSeconds;
		return false;
	}
	if (NowSeconds - M_NoNearerSince < TooLongSeconds)
	{
		return false;
	}
	M_NoNearerSince = -1.0;
	return true;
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
	if (TryWalkOnToOrderedFloor(Result))
	{
		return true;
	}
	if (Result == EPathFollowingResult::Blocked)
	{
		return not GetStandsOnNavmesh() && TryStartActiveMoveNearMates();
	}
	return Result == EPathFollowingResult::Aborted && M_AISquadUnit->GetHasLostPath() && TryWalkOnAfterLostPath();
}

bool ASquadUnit::TryWalkOnToOrderedFloor(const EPathFollowingResult::Type Result)
{
	const UClimbableRuinSubsystem* const Ruins = GetWorld()->GetSubsystem<UClimbableRuinSubsystem>();
	const bool bHasStopped = Result == EPathFollowingResult::Success || Result == EPathFollowingResult::Blocked;
	if (not IsValid(Ruins) || not bHasStopped)
	{
		return false;
	}
	constexpr double IsThereCm = 200.0;
	const bool bHasOwnPlace = M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::None;
	const FVector Goal = bHasOwnPlace ? GetArrivalLocationForPlannedPosition(M_PlayerPlannedPosition) : M_UnstartedMove.Goal;
	const FVector Feet = GetActorLocation() - FVector::UpVector * GetSimpleCollisionHalfHeight();
	// On the last steps of a stairs he is close to his place on the floor beside it, but not there.
	const bool bIsBehindRailing = GetIsBehindRailing(Goal);
	const bool bIsHeldUp = Result == EPathFollowingResult::Blocked && (bIsBehindRailing || FVector::Dist2D(Feet, Goal) > IsThereCm)
		&& (Ruins->GetIsUpstairs(Goal) || Ruins->GetIsUpstairs(Feet));
	if (not (bIsHeldUp || bIsBehindRailing || Ruins->GetIsOnOtherFloor(Feet, Goal)) || not M_UnstartedMove.TryNoteFloorTry())
	{
		return false;
	}
	UE_LOG(LogRTSUnstartedMove, Display, TEXT("RTS_UNSTARTED_MOVE %s stopped at %s on his way to a floor at %s, walks on"), *GetName(),
	       *Feet.ToCompactString(), *Goal.ToCompactString());
	if (bIsHeldUp && M_UnstartedMove.NoteHeldUpAt(Feet))
	{
		StepAlongPath(Goal);
	}
	if (bHasOwnPlace)
	{
		StartPlannedMoveRetries();
		return true;
	}
	StartUnstartedMoveTimer();
	return true;
}

void ASquadUnit::StepAlongPath(const FVector& Goal)
{
	constexpr double StepCm = 100.0;
	const FVector Feet = GetActorLocation() - FVector::UpVector * GetSimpleCollisionHalfHeight();
	const FNavPathSharedPtr Path = FindPathFrom(Feet, MakeSoldierMoveRequest(Goal));
	if (not Path.IsValid() || not Path->IsValid() || not GetMayBePlacedNearMates())
	{
		return;
	}
	const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
	double Left = StepCm;
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		const FVector From = Points[Index - 1].Location;
		const FVector To = Points[Index].Location;
		const double Length = FVector::Dist(From, To);
		if (Length >= Left)
		{
			PlaceNearMates(FMath::Lerp(From, To, Left / Length), TEXT("held up twice at the same spot"));
			return;
		}
		Left -= Length;
	}
}

bool ASquadUnit::TryLeaveSpotUnderPath()
{
	const UClimbableRuinSubsystem* const Ruins = GetWorld()->GetSubsystem<UClimbableRuinSubsystem>();
	if (M_ActiveCommand != EAbilityID::IdMove || not IsValid(Ruins) || not GetIsPathFollowingActive())
	{
		return false;
	}
	const FVector Next = M_AISquadUnit->GetPathFollowingComponent()->GetCurrentTargetLocation();
	const FVector Feet = GetActorLocation() - FVector::UpVector * GetSimpleCollisionHalfHeight();
	if (not Ruins->GetIsOnOtherFloor(Feet, Next))
	{
		M_UnstartedMove.NoteOnPath();
		return false;
	}
	if (not M_UnstartedMove.NoteOtherFloorThanPath(Feet, Next, GetWorld()->GetTimeSeconds()) || not M_UnstartedMove.TryNoteFloorTry())
	{
		return false;
	}
	UE_LOG(LogRTSUnstartedMove, Display, TEXT("RTS_UNSTARTED_MOVE %s at %s is on another floor than his next path point %s, gets a new path"),
	       *GetName(), *Feet.ToCompactString(), *Next.ToCompactString());
	// Unbound first, so that the end of the old path is not taken for the end of the command.
	M_AISquadUnit->ReceiveMoveCompleted.RemoveDynamic(this, &ASquadUnit::OnMoveCompleted);
	M_AISquadUnit->StopMovement();
	if (M_PlayerPlannedPosition.Type != ESquadPlannedPositionType::None)
	{
		StartPlannedMoveRetries();
		return true;
	}
	StartUnstartedMoveTimer();
	return true;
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
