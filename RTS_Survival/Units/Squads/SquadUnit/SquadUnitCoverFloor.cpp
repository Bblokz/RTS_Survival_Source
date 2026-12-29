// Copyright (C) Bas Blokzijl - All rights reserved.

// Cover on the floors of climbable ruins (UClimbableRuinComponent). Cover movement measures distances seen from above, which is
// right on open ground; with floors on top of each other a soldier in the street would count as arrived at cover over his head.

#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

#include "NavigationSystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AISquadUnit/AISquadUnit.h"

bool ASquadUnit::GetIsOnFloorOf(const FVector& Place) const
{
	return GetIsAtHeightOf(Place) && not GetIsBehindRailing(Place);
}

bool ASquadUnit::GetIsAtHeightOf(const FVector& Place) const
{
	const UWorld* const World = GetWorld();
	const UClimbableRuinSubsystem* const Ruins = IsValid(World) ? World->GetSubsystem<UClimbableRuinSubsystem>() : nullptr;
	const FVector Feet = GetActorLocation() - FVector::UpVector * GetSimpleCollisionHalfHeight();
	return not IsValid(Ruins) || not Ruins->GetIsOnOtherFloor(Feet, Place);
}

bool ASquadUnit::GetIsBehindRailing(const FVector& Place) const
{
	const UWorld* const World = GetWorld();
	const UClimbableRuinSubsystem* const Ruins = IsValid(World) ? World->GetSubsystem<UClimbableRuinSubsystem>() : nullptr;
	const FVector Feet = GetActorLocation() - FVector::UpVector * GetSimpleCollisionHalfHeight();
	// Nearer he is there; farther no arrival check asks.
	constexpr double IsThereCm = 60.0;
	constexpr double ArrivalReachCm = 400.0;
	const double Distance = FVector::Dist2D(Feet, Place);
	if (not IsValid(Ruins) || Distance < IsThereCm || Distance > ArrivalReachCm || not IsValid(M_AISquadUnit) ||
		not Ruins->GetIsUpstairs(Place))
	{
		return false;
	}
	FVector EdgeOfFloor;
	return UNavigationSystemV1::NavigationRaycast(GetWorld(), Feet, Place, EdgeOfFloor, M_AISquadUnit->GetDefaultNavigationFilterClass(),
	                                              M_AISquadUnit) && FVector::Dist2D(EdgeOfFloor, Place) > IsThereCm;
}

bool ASquadUnit::GetHasRoomForCoverEnterClip(const FRTSCoverPoint& CoverPoint, const FVector& ClipStart) const
{
	UWorld* const World = GetWorld();
	const UClimbableRuinSubsystem* const Ruins = IsValid(World) ? World->GetSubsystem<UClimbableRuinSubsystem>() : nullptr;
	if (not IsValid(Ruins) || not IsValid(M_AISquadUnit) || not Ruins->GetIsUpstairs(CoverPoint.Location))
	{
		return true;
	}
	FVector EdgeOfFloor;
	return not UNavigationSystemV1::NavigationRaycast(
		World, CoverPoint.Location, ClipStart, EdgeOfFloor, M_AISquadUnit->GetDefaultNavigationFilterClass(), M_AISquadUnit);
}
