// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltTypes.h"

/** Numbers of the route planner only. Starting values, chosen on the plots of Saved/ForgeMeltKit/part5. In centimetres. */
namespace ForgeMeltRouteRules
{
	constexpr double SameSpot = 1.0e-3;
	// The ground is sampled this often along the line, and beside it at every fourth of those.
	constexpr double StationStep = 100.0;
	constexpr int32 StationsPerSide = 4;
	// The pool at the end of the line reaches past it.
	constexpr double SampledPastEnd = 400.0;
	// The ground may stand this far over the bed: the metal at 42 still covers it.
	constexpr double FlowAllowance = 25.0;
	// And this much more at the sides, where the rim at 60 covers it.
	constexpr double SideExtra = 20.0;
	// Where it can choose, the bed lies no deeper than this, also at the sides: more, and soil shows in an empty trough.
	constexpr double WantedSink = 5.0;
	// More, and soil shows in an empty basin; this also counts at the sides of a step.
	constexpr double StepAllowance = 8.0;
	// The same for the first step of a stair at a pool that stands already: that pool cannot be moved or raised.
	constexpr double StartStepAllowance = 8.0;
	// Steps and pools of a stair stand at most this far above the ground, and at the sides of its base at most this far.
	constexpr double LargestStepGap = 300.0;
	constexpr double LargestStepSideGap = 380.0;
	// Steepest fall of a bed; over a cliff it comes down on piers.
	constexpr double LargestFall = 0.6;
}

/**
 * @brief The ground under one line, sampled once; everything else in the planner reads it from here.
 * Stations are counted from the start, so that a longer line does not move them.
 */
struct FForgeMeltRouteGround
{
	double Length = 0.0;
	// Stations before this index are a whole number of steps from the start; the one with this index is the line's end.
	int32 EndIndex = 0;
	TArray<double> Distances;
	TArray<double> Centre;
	// What the bed has to stay above, and what a stair base has to reach.
	TArray<double> Top;
	// The highest ground over the whole width of a stair.
	TArray<double> StepTop;
	TArray<double> Bottom;
	// Where the bed likes to lie.
	TArray<double> Smooth;

	FForgeMeltRouteGround(const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain);

	/** @return The last station at or before a distance that has another one after it. */
	int32 GetIndexBefore(double Distance) const;
	int32 GetIndexAfter(double Distance) const;
	double GetValue(const TArray<double>& Values, double Distance) const;
	double GetHighest(const TArray<double>& Values, double From, double To) const;
	double GetLowest(const TArray<double>& Values, double From, double To) const;

private:
	void SampleCentre(const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain);
	void SampleSides(const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain);
	void SmoothCentre();
};
