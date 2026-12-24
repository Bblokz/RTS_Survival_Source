// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltRouteGround.h"

/** @brief How far metal gets from a pool by itself, and between which levels its bed can lie on the way. */
struct FForgeMeltFlowReach
{
	double Start = 0.0;
	double StartBed = 0.0;
	// The first station that is too high for the metal; none when it reaches the end of the line.
	int32 BlockIndex = INDEX_NONE;
	int32 FirstIndex = 0;
	// From FirstIndex on: the highest and the lowest bed possible at a station.
	TArray<double> Highest;
	TArray<double> Lowest;

	FForgeMeltFlowReach(const FForgeMeltRouteGround& Ground, double InStart, double InStartBed);

	bool GetIsReached(const FForgeMeltRouteGround& Ground, double Distance) const;
	/** Only for a distance that is reached. */
	double GetHighestBed(const FForgeMeltRouteGround& Ground, double Distance) const;
	double GetLowestBed(const FForgeMeltRouteGround& Ground, double Distance) const;
};

/** @brief One way to stand a stair on the line. */
struct FForgeMeltStairPlace
{
	double LineStart = 0.0;
	double LineEnd = 0.0;
	double FootBed = 0.0;
	double HeadBed = 0.0;
	double Cost = 0.0;
	int32 StepCount = 0;
	// Metal runs on well past the hill from its head.
	bool bSolvesHill = false;
	bool bIsNearHill = false;
};

/** A rule that is left out to find out why no stair fits. */
enum class EForgeMeltIgnoredRule : uint8
{
	None,
	StraightLine,
	PartLengths,
	PoolRoom
};

struct FForgeMeltStairSettings
{
	// From and to of every straight stretch of the line.
	TArray<FVector2D> Straights;
	// A hill that goes on to near the end of the line is climbed at once: there is no room for another stair after it.
	bool bClimbsToEnd = false;
	EForgeMeltIgnoredRule IgnoredRule = EForgeMeltIgnoredRule::None;
};

/**
 * @brief Tries the places for a stair near the spot where a flow is blocked and keeps the cheapest.
 * It only looks a fixed distance past the hill, so that a stair stays where it is while the line grows.
 */
class FForgeMeltStairSearch
{
public:
	FForgeMeltStairSearch(
		const FForgeMeltRouteGround& InGround, const FForgeMeltFlowReach& InReach, const FForgeMeltStairSettings& InSettings);

	/** @return Whether a stair fits anywhere. */
	bool FindBest(FForgeMeltStairPlace& OutPlace);

private:
	/** The limits that the steps put on the rise of one step, narrowed step by step. */
	struct FRiseLimits
	{
		double Smallest = ForgeMeltRules::SmallestStepRise;
		double Largest = ForgeMeltRules::LargestStepRise;
		double StepGroundSum = 0.0;
	};

	// Only live during one call of the planner, which owns these.
	const FForgeMeltRouteGround& M_Ground;
	const FForgeMeltFlowReach& M_Reach;
	const FForgeMeltStairSettings& M_Settings;
	const double M_BlockDistance;
	TArray<FForgeMeltStairPlace> M_Places;

	bool GetFootBed(double LineStart, double& OutBed) const;
	double GetStraightEnd(double LineStart) const;
	bool GetIsEndAllowed(double LineEnd) const;
	/** Tries stairs of every length that end at a distance and start no earlier than FirstStart. */
	void TryEndAt(double LineEnd, double FirstStart);
	/** @param OnlyStepCount Tries this number of steps only; zero tries them all. */
	void TryStart(double LineStart, int32 OnlyStepCount);
	/** @return False when no rise fits all steps so far. */
	bool AddStep(double LineStart, double FootBed, int32 StepCount, FRiseLimits& InOutLimits) const;
	void TryHead(double LineStart, double FootBed, int32 StepCount, FRiseLimits Limits);
	void SetCost(const FRiseLimits& Limits, FForgeMeltStairPlace& InOutPlace) const;
	const FForgeMeltStairPlace* PickCheapest() const;
};
