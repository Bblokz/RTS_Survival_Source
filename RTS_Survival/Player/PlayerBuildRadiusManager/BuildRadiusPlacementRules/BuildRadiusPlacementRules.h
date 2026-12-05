// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief The build radius rules that placement checks share, kept free of actors so automation tests run them as is.
 * ACPPConstructionPreview uses the footprint square rule; the trench and barbed wire placement use the barrier rule.
 * See Docs/UI/BuildRadiusZone.md.
 */
struct RTS_SURVIVAL_API FBuildRadiusPlacementRules
{
	/**
	 * @brief A building may stick out of a radius as long as one of its grid squares is inside, so the distance
	 * that counts is the one to the nearest square, measured on the ground like the drawn zone.
	 * @param SquareCenters World XY centres of the grid squares under the placement.
	 * @param FallbackLocation Used when there are no squares (no grid overlay): the placement's own location.
	 * @param HostLocation The owner of the build radius.
	 * @return XY distance in cm from the host to the nearest square, or to the fallback without squares.
	 */
	static float GetDistanceToNearestSquare(const TArray<FVector2D>& SquareCenters, const FVector2D& FallbackLocation,
	                                        const FVector2D& HostLocation);

	/**
	 * @param SquareCenters World XY centres of the grid squares under the placement.
	 * @param FallbackLocation Used when there are no squares.
	 * @param HostLocation The owner of the build radius.
	 * @param Radius The build radius in cm.
	 * @return Whether any square centre (or the fallback) lies inside the radius; the border counts as inside.
	 */
	static bool GetIsAnySquareInRadius(const TArray<FVector2D>& SquareCenters, const FVector2D& FallbackLocation,
	                                   const FVector2D& HostLocation, const float Radius);

	/** @return The radius a barrier (trench, barbed wire) may use: the build radius times BarrierBuildRadiusMlt. */
	static float GetBarrierRadius(const float BuildRadius);

	/**
	 * @param Location A trench piece or wire post.
	 * @param HostLocation The owner of the build radius.
	 * @param BuildRadius The regular build radius in cm; the barrier bonus is applied here.
	 * @return Whether a barrier may be placed at the location for this radius.
	 */
	static bool GetIsBarrierLocationInRadius(const FVector& Location, const FVector& HostLocation,
	                                         const float BuildRadius);
};
