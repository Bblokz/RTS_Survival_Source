// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief Decisions of the heavy charge layer that need no world, so tests can run them. */
namespace ChargeLayerRules
{
	/**
	 * @brief A wall in front moves the charge towards the vehicle; it never goes into the wall.
	 * @param WantedDistance Where the arms set the charge down, from the middle of the vehicle.
	 * @param FreeDistance How far the way ahead is free.
	 * @param LeastDistance Nearer than this the charge would stand in the vehicle itself.
	 * @return Distance to use, or unset when there is no room at all.
	 */
	inline TOptional<float> GetPlaceDistance(const float WantedDistance, const float FreeDistance,
	                                         const float LeastDistance)
	{
		if (FreeDistance < LeastDistance)
		{
			return {};
		}
		return FMath::Min(WantedDistance, FreeDistance);
	}

	/** @return Whether a vehicle that cannot come closer lays the charge where it stands: the blast reaches the place. */
	inline bool GetMayLayFromHere(const float DistanceToTarget, const float BlastRadius)
	{
		constexpr float UsefulShareOfBlast = 0.75f;
		return DistanceToTarget <= BlastRadius * UsefulShareOfBlast;
	}

	/**
	 * @param HullYaw Yaw of the hull in degrees.
	 * @param ToTarget Direction to the aimed place, on the ground.
	 * @return Whether the hull points at the place well enough. A place under the hull has no useful direction.
	 */
	inline bool GetIsFacing(const float HullYaw, const FVector2D& ToTarget)
	{
		constexpr float ToleranceDegrees = 5.f;
		constexpr float NearestCm = 150.f;
		const float TargetYaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(ToTarget.Y, ToTarget.X)));
		return ToTarget.Size() < NearestCm
			|| FMath::Abs(FMath::FindDeltaAngleDegrees(HullYaw, TargetYaw)) <= ToleranceDegrees;
	}

	/**
	 * @brief Arms that are called back halfway turn round where they are instead of jumping to the ground.
	 * @param LoweredShare 0 stowed, 1 fully lowered.
	 * @return Share of the raising clip to skip.
	 */
	inline float GetRaiseStartShare(const float LoweredShare)
	{
		return 1.f - FMath::Clamp(LoweredShare, 0.f, 1.f);
	}
}
