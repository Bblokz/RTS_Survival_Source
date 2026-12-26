// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief The height of the landscape, traced once per square metre and then remembered: planning asks for it very often. */
class FShieldRailGround
{
public:
	explicit FShieldRailGround(const UWorld& World)
		: M_World(&World)
	{
	}

	/** @return The height between the four grid points round a point; always the same for the same point. */
	double GetHeight(const FVector2D& Point);

	/**
	 * @brief Measures the ground under a platform.
	 * @param Centre Middle of the platform.
	 * @param YawDegrees Its yaw.
	 * @param HalfExtent Its half size.
	 * @return Lowest and highest ground, X and Y.
	 */
	FVector2D GetRange(const FVector2D& Centre, double YawDegrees, const FVector2D& HalfExtent);

private:
	TWeakObjectPtr<const UWorld> M_World;
	TMap<FIntPoint, float> M_Heights;
	// Stands in where there is no ground.
	float M_LastHeight = 0.0f;

	double GetGridHeight(const FIntPoint& Cell);
};
