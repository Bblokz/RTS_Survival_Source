// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ClimbableRuinSubsystem.h"

#include "ClimbableRuinComponent.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

void UClimbableRuinSubsystem::RegisterRuin(const UClimbableRuinComponent& Ruin)
{
	M_Ruins.AddUnique(&Ruin);
}

void UClimbableRuinSubsystem::UnregisterRuin(const UClimbableRuinComponent& Ruin)
{
	M_Ruins.RemoveAllSwap([&Ruin](const TWeakObjectPtr<const UClimbableRuinComponent>& Known)
	{
		return not Known.IsValid() || Known.Get() == &Ruin;
	});
}

bool UClimbableRuinSubsystem::GetIsOnOtherFloor(const FVector& Feet, const FVector& Place) const
{
	constexpr double SameFloorHeight = 150.0;
	return FMath::Abs(Feet.Z - Place.Z) > SameFloorHeight && (GetIsUpstairs(Feet) || GetIsUpstairs(Place));
}

AActor* UClimbableRuinSubsystem::FindRuinShotFrom(const FVector& Muzzle, const FVector& Direction) const
{
	const FVector Feet = GetFeetOfShooter(Muzzle, Direction);
	const TWeakObjectPtr<const UClimbableRuinComponent>* const Ruin = M_Ruins.FindByPredicate(
		[&Feet](const TWeakObjectPtr<const UClimbableRuinComponent>& Candidate)
		{
			return Candidate.IsValid() && Candidate->GetIsUpstairs(Feet);
		});
	return Ruin != nullptr ? (*Ruin)->GetOwner() : nullptr;
}

FVector UClimbableRuinSubsystem::GetFeetOfShooter(const FVector& Muzzle, const FVector& Direction)
{
	constexpr double MuzzleHeight = 125.0;
	constexpr double WeaponReach = 100.0;
	return Muzzle - Direction.GetSafeNormal2D() * WeaponReach - FVector::UpVector * MuzzleHeight;
}

FVector UClimbableRuinSubsystem::GetStreetLevel(const FVector& Place) const
{
	constexpr double TraceDepth = 3000.0;
	const UWorld* const World = GetWorld();
	FHitResult Ground;
	if (not IsValid(World) || not GetIsUpstairs(Place) || not World->LineTraceSingleByChannel(
		Ground, Place, Place - FVector::UpVector * TraceDepth, COLLISION_TRACE_LANDSCAPE))
	{
		return Place;
	}
	return Ground.ImpactPoint;
}

bool UClimbableRuinSubsystem::TryGetPlaceOnFloor(const FVector& Place, const ANavigationData* const Navmesh, FVector& OutPlace) const
{
	// The low box first: a click on a window sill must not find the floor above.
	constexpr double Across = 200.0;
	constexpr double Heights[] = {80.0, 170.0};
	const UNavigationSystemV1* const Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	if (not IsValid(Navigation) || not GetIsUpstairs(Place))
	{
		return false;
	}
	for (const double Height : Heights)
	{
		FNavLocation Projected;
		if (Navigation->ProjectPointToNavigation(Place, Projected, FVector(Across, Across, Height), Navmesh))
		{
			OutPlace = Projected.Location;
			return true;
		}
	}
	return false;
}

bool UClimbableRuinSubsystem::GetIsOnSteps(const FVector& Place) const
{
	return M_Ruins.ContainsByPredicate([&Place](const TWeakObjectPtr<const UClimbableRuinComponent>& Ruin)
	{
		return Ruin.IsValid() && Ruin->GetIsOnSteps(Place);
	});
}

bool UClimbableRuinSubsystem::GetIsUpstairs(const FVector& Place) const
{
	return M_Ruins.ContainsByPredicate([&Place](const TWeakObjectPtr<const UClimbableRuinComponent>& Ruin)
	{
		return Ruin.IsValid() && Ruin->GetIsUpstairs(Place);
	});
}
