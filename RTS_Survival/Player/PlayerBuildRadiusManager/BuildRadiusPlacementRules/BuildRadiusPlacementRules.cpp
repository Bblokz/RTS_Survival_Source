// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BuildRadiusPlacementRules.h"

#include "RTS_Survival/DeveloperSettings.h"

float FBuildRadiusPlacementRules::GetDistanceToNearestSquare(const TArray<FVector2D>& SquareCenters,
                                                             const FVector2D& FallbackLocation,
                                                             const FVector2D& HostLocation)
{
	if (SquareCenters.IsEmpty())
	{
		return FVector2D::Distance(FallbackLocation, HostLocation);
	}
	float ClosestDistance = TNumericLimits<float>::Max();
	for (const FVector2D& SquareCenter : SquareCenters)
	{
		ClosestDistance = FMath::Min(ClosestDistance, FVector2D::Distance(SquareCenter, HostLocation));
	}
	return ClosestDistance;
}

bool FBuildRadiusPlacementRules::GetIsAnySquareInRadius(const TArray<FVector2D>& SquareCenters,
                                                        const FVector2D& FallbackLocation,
                                                        const FVector2D& HostLocation, const float Radius)
{
	return GetDistanceToNearestSquare(SquareCenters, FallbackLocation, HostLocation) <= Radius;
}

float FBuildRadiusPlacementRules::GetBarrierRadius(const float BuildRadius)
{
	return BuildRadius * DeveloperSettings::GameBalance::BuildingRadii::BarrierBuildRadiusMlt;
}

bool FBuildRadiusPlacementRules::GetIsBarrierLocationInRadius(const FVector& Location, const FVector& HostLocation,
                                                              const float BuildRadius)
{
	return FVector::Dist(Location, HostLocation) <= GetBarrierRadius(BuildRadius);
}
