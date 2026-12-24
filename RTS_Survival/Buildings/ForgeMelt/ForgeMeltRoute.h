// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltTypes.h"

/** @brief One channel of a planned line: a flow channel or a stair, from pool centre to pool centre. */
struct FForgeMeltRoutePart
{
	EForgeMeltChannelKind Kind = EForgeMeltChannelKind::Flow;
	// Where it lies on the line it was planned on.
	double LineStart = 0.0;
	double LineEnd = 0.0;
	FForgeMeltCurve Curve;
	// First and last knot are its ends. The bed never rises downstream on a flow channel, except on refused
	// parts; on a stair it rises evenly.
	TArray<FForgeMeltKnot> Knots;
	// Stairs only.
	int32 StepCount = 0;
};

struct FForgeMeltRoute
{
	TArray<FForgeMeltRoutePart> Parts;
	// Empty when the whole line can be laid. The parts are then complete; with failures they show as much as possible.
	TArray<FForgeMeltFailure> Failures;

	EForgeMeltRefusal GetRefusal() const { return Failures.IsEmpty() ? EForgeMeltRefusal::None : Failures[0].Reason; }
};

namespace ForgeMeltRoute
{
	/** @return Bed level at a distance along a part or a channel; clamped to its ends. */
	double GetBed(const TArray<FForgeMeltKnot>& Knots, double Distance);
	double GetGround(const TArray<FForgeMeltKnot>& Knots, double Distance);
	/** @return Distance between the centres of the pools at both ends of a stair. */
	double GetStairLength(int32 StepCount);

	/**
	 * @brief Finds how metal runs along a line: down over the ground, level on piers over dips, and up stairs.
	 * @param Curve The line on the ground plan.
	 * @param Terrain Ground height and blocked areas.
	 * @param StartBed Bed level it has to start with; unset starts on the ground.
	 */
	FForgeMeltRoute PlanRoute(
		const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain, const TOptional<double>& StartBed);
}
