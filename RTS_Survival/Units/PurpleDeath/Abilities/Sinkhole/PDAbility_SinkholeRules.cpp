// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_SinkholeRules.h"

#include "PDAbility_SinkholeNumbers.h"

void FPDSinkholeClock::Advance(const float DeltaSeconds)
{
	using namespace PDAbilitySinkholeNumbers;
	Seconds += DeltaSeconds;
	if (Seconds >= StuckSeconds - RiseSeconds)
	{
		bIsRising = true;
	}
	Alpha = bIsRising
		        ? FMath::Max(Alpha - DeltaSeconds / RiseSeconds, 0.f)
		        : FMath::Min(Alpha + DeltaSeconds / SinkSeconds, 1.f);
}

bool PDSinkholeRules::GetCanBeDragged(const FPDSinkholeVictim& Victim)
{
	return Victim.bIsTrackedVehicle && Victim.bIsAlive && Victim.bIsHostile && Victim.bIsOnTheGround
		&& not Victim.bIsDeployedBuilding && not Victim.bIsAnchored && not Victim.bIsTooHeavy
		&& not Victim.bIsInTow && not Victim.bIsOnStructure && not Victim.bIsHeld;
}

float PDSinkholeRules::GetSinkDepthCm(const float HullHeightCm, const float WholeHeightCm)
{
	using namespace PDAbilitySinkholeNumbers;
	const float Most = FMath::Max(HullHeightCm, 0.f) * MostHullShare;
	return FMath::Min(FMath::Max(WholeHeightCm * SinkShare, LeastDepthCm), Most);
}

float PDSinkholeRules::GetAimLiftCm(const float AimAboveBellyCm, const float DepthCm, const float WholeHeightCm)
{
	const float AimNow = AimAboveBellyCm - DepthCm;
	// Half way up what sticks out, and never higher than the point was to begin with.
	const float Wanted = FMath::Min(FMath::Max(AimNow, (WholeHeightCm - DepthCm) * 0.5f), AimAboveBellyCm);
	return FMath::Max(Wanted - AimNow, 0.f);
}

FTransform PDSinkholeRules::GetSunkTransform(const FTransform& Start, const FVector& BellyPivot,
                                             const FVector& TowardsWorm, const float DepthCm, const float Amount)
{
	if (Amount <= 0.f)
	{
		return Start;
	}
	// This axis takes a point on the worm's side downwards.
	const FVector Axis = FVector::CrossProduct(FVector::UpVector, TowardsWorm.GetSafeNormal2D());
	const FQuat Lean = Axis.IsNearlyZero()
		                   ? FQuat::Identity
		                   : FQuat(Axis.GetSafeNormal(),
		                           FMath::DegreesToRadians(PDAbilitySinkholeNumbers::LeanDegrees * Amount));
	const FVector Location = BellyPivot + Lean.RotateVector(Start.GetLocation() - BellyPivot)
		- FVector(0.f, 0.f, DepthCm * Amount);
	return FTransform(Lean * Start.GetRotation(), Location, Start.GetScale3D());
}
