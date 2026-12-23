// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltRouteStairs.h"

#include "ForgeMeltRoute.h"

namespace ForgeMeltRouteStairsPrivate
{
	constexpr int32 LargestStepCount = 24;
	// How far past the hill the metal has to get for a stair to solve it.
	constexpr double LookAhead = 2000.0;
	// A stair may stand this far before the hill, when there is nothing nearer than the second number.
	constexpr double LargestStepBack = 6000.0;
	constexpr double NearStepBack = 2500.0;
	// Of the stairs that solve a hill, only those ending within this of the first are compared.
	constexpr double SettleLength = 1500.0;

	// Costs are lengths of channel in centimetres; the gaps count per centimetre of height.
	constexpr double StepGapCost = 1.0;
	constexpr double HeadGapCost = 2.0;
	constexpr double StepBackCost = 0.3;
	constexpr double StairCost = 1500.0;
	constexpr double NoRoomAfterFactor = 4.0;

	/** @return Shortest rest of a line that takes a flow channel and another stair. */
	double GetTailLength()
	{
		return ForgeMeltRules::ShortestFlowChannel + ForgeMeltRoute::GetStairLength(ForgeMeltRules::SmallestStepCount);
	}
}

FForgeMeltFlowReach::FForgeMeltFlowReach(
	const FForgeMeltRouteGround& Ground, const double InStart, const double InStartBed)
	: Start(InStart), StartBed(InStartBed), FirstIndex(Ground.GetIndexAfter(InStart))
{
	using namespace ForgeMeltRouteRules;
	double HighestBed = StartBed;
	double LowestBed = StartBed;
	for (int32 StationIndex = FirstIndex; StationIndex <= Ground.EndIndex; ++StationIndex)
	{
		const double GroundLimit = Ground.Top[StationIndex] - FlowAllowance;
		if (GroundLimit > HighestBed + SameSpot)
		{
			BlockIndex = StationIndex;
			return;
		}
		// The bed is level inside the pool it starts from.
		const double PreviousDistance = StationIndex > 0 ? Ground.Distances[StationIndex - 1] : 0.0;
		const double FallStart = FMath::Max(Start + ForgeMeltKit::PoolRadius, PreviousDistance);
		const double FallLength = FMath::Max(0.0, Ground.Distances[StationIndex] - FallStart);
		LowestBed = FMath::Max(GroundLimit, LowestBed - LargestFall * FallLength);
		HighestBed = FMath::Min(HighestBed, Ground.Centre[StationIndex] + ForgeMeltRules::LargestPierHeight);
		HighestBed = FMath::Max(HighestBed, LowestBed);
		Highest.Add(HighestBed);
		Lowest.Add(LowestBed);
	}
}

bool FForgeMeltFlowReach::GetIsReached(const FForgeMeltRouteGround& Ground, const double Distance) const
{
	return Highest.IsValidIndex(Ground.GetIndexAfter(Distance) - FirstIndex);
}

double FForgeMeltFlowReach::GetHighestBed(const FForgeMeltRouteGround& Ground, const double Distance) const
{
	const int32 Index = Ground.GetIndexAfter(Distance) - FirstIndex;
	return Highest.IsValidIndex(Index) ? Highest[Index] : StartBed;
}

double FForgeMeltFlowReach::GetLowestBed(const FForgeMeltRouteGround& Ground, const double Distance) const
{
	const int32 Index = Ground.GetIndexBefore(Distance) - FirstIndex;
	return Lowest.IsValidIndex(Index) ? Lowest[Index] : StartBed;
}

FForgeMeltStairSearch::FForgeMeltStairSearch(
	const FForgeMeltRouteGround& InGround, const FForgeMeltFlowReach& InReach, const FForgeMeltStairSettings& InSettings)
	: M_Ground(InGround), M_Reach(InReach), M_Settings(InSettings),
	  M_BlockDistance(InGround.Distances[FMath::Max(InReach.BlockIndex, 0)])
{
}

bool FForgeMeltStairSearch::FindBest(FForgeMeltStairPlace& OutPlace)
{
	using namespace ForgeMeltRouteStairsPrivate;
	constexpr int32 AllStepCounts = 0;
	M_Places.Reset();
	if (M_BlockDistance - M_Reach.Start <= LargestStepBack)
	{
		TryStart(M_Reach.Start, AllStepCounts);
	}
	const bool bIgnoresLengths = M_Settings.IgnoredRule == EForgeMeltIgnoredRule::PartLengths;
	const double ShortestFlow = bIgnoresLengths ? 0.0 : ForgeMeltRules::ShortestFlowChannel;
	const double FirstStart = FMath::Max(M_BlockDistance - LargestStepBack, M_Reach.Start + ShortestFlow);
	for (int32 StationIndex = M_Ground.GetIndexAfter(FirstStart);
	     StationIndex < M_Ground.EndIndex && M_Ground.Distances[StationIndex] < M_BlockDistance; ++StationIndex)
	{
		TryStart(M_Ground.Distances[StationIndex], AllStepCounts);
	}
	// Near its end the line takes only a stair that ends right there, or leaves just enough for a flow channel.
	TryEndAt(M_Ground.Length - ForgeMeltRules::ShortestFlowChannel, FirstStart);
	TryEndAt(M_Ground.Length, FirstStart);
	const FForgeMeltStairPlace* Cheapest = PickCheapest();
	if (not Cheapest)
	{
		return false;
	}
	OutPlace = *Cheapest;
	return true;
}

void FForgeMeltStairSearch::TryEndAt(const double LineEnd, const double FirstStart)
{
	using namespace ForgeMeltRouteStairsPrivate;
	for (int32 StepCount = ForgeMeltRules::SmallestStepCount; StepCount <= LargestStepCount; ++StepCount)
	{
		const double LineStart = LineEnd - ForgeMeltRoute::GetStairLength(StepCount);
		if (LineStart >= FirstStart - ForgeMeltRouteRules::SameSpot && LineStart < M_BlockDistance)
		{
			TryStart(LineStart, StepCount);
		}
	}
}

bool FForgeMeltStairSearch::GetFootBed(const double LineStart, double& OutBed) const
{
	using namespace ForgeMeltRouteRules;
	if (LineStart <= M_Reach.Start + SameSpot)
	{
		OutBed = M_Reach.StartBed;
		return true;
	}
	if (not M_Reach.GetIsReached(M_Ground, LineStart))
	{
		return false;
	}
	// As high as the metal can arrive: that leaves the least to climb.
	OutBed = FMath::Min(
		M_Reach.GetHighestBed(M_Ground, LineStart), M_Ground.GetValue(M_Ground.Centre, LineStart) + LargestStepGap);
	if (OutBed < M_Reach.GetLowestBed(M_Ground, LineStart - ForgeMeltKit::PoolRadius))
	{
		return false;
	}
	if (M_Settings.IgnoredRule == EForgeMeltIgnoredRule::PoolRoom)
	{
		return true;
	}
	const double PoolGround = M_Ground.GetHighest(
		M_Ground.Top, LineStart - ForgeMeltKit::PoolRadius,
		LineStart + ForgeMeltKit::PoolRadius + ForgeMeltKit::StairFootLength);
	return OutBed >= PoolGround - FlowAllowance;
}

double FForgeMeltStairSearch::GetStraightEnd(const double LineStart) const
{
	if (M_Settings.IgnoredRule == EForgeMeltIgnoredRule::StraightLine)
	{
		return M_Ground.Length;
	}
	double StraightEnd = -1.0;
	for (const FVector2D& Straight : M_Settings.Straights)
	{
		if (LineStart >= Straight.X - ForgeMeltRouteRules::SameSpot && LineStart <= Straight.Y)
		{
			StraightEnd = FMath::Max(StraightEnd, Straight.Y);
		}
	}
	return FMath::Min(StraightEnd, M_Ground.Length);
}

bool FForgeMeltStairSearch::GetIsEndAllowed(const double LineEnd) const
{
	const double Rest = M_Ground.Length - LineEnd;
	return M_Settings.IgnoredRule == EForgeMeltIgnoredRule::PartLengths ||
		Rest >= ForgeMeltRules::ShortestFlowChannel || FMath::Abs(Rest) < ForgeMeltRouteRules::SameSpot;
}

void FForgeMeltStairSearch::TryStart(const double LineStart, const int32 OnlyStepCount)
{
	double FootBed = 0.0;
	if (not GetFootBed(LineStart, FootBed))
	{
		return;
	}
	const double FurthestEnd = GetStraightEnd(LineStart) + ForgeMeltRouteRules::SameSpot;
	const int32 LastStepCount = OnlyStepCount > 0 ? OnlyStepCount : ForgeMeltRouteStairsPrivate::LargestStepCount;
	FRiseLimits Limits;
	for (int32 StepCount = 1; StepCount <= LastStepCount; ++StepCount)
	{
		const double LineEnd = LineStart + ForgeMeltRoute::GetStairLength(StepCount);
		if (LineEnd > FurthestEnd || not AddStep(LineStart, FootBed, StepCount, Limits))
		{
			return;
		}
		const bool bIsWanted = OnlyStepCount > 0
			                       ? StepCount == OnlyStepCount
			                       : StepCount >= ForgeMeltRules::SmallestStepCount;
		if (bIsWanted && GetIsEndAllowed(LineEnd))
		{
			TryHead(LineStart, FootBed, StepCount, Limits);
		}
	}
}

bool FForgeMeltStairSearch::AddStep(
	const double LineStart, const double FootBed, const int32 StepCount, FRiseLimits& InOutLimits) const
{
	using namespace ForgeMeltRouteRules;
	constexpr double HalfStep = ForgeMeltKit::StepSpacing * 0.5;
	const double StepCentre = LineStart + ForgeMeltKit::PoolRadius + ForgeMeltKit::StairFootLength +
		ForgeMeltKit::StepSpacing * (StepCount - 0.5);
	const bool bIsAtGivenPool = StepCount == 1 && LineStart <= M_Reach.Start + SameSpot;
	const double LowestLevel =
		M_Ground.GetHighest(M_Ground.StepTop, StepCentre - HalfStep, StepCentre + HalfStep) -
		(bIsAtGivenPool ? StartStepAllowance : StepAllowance);
	const double HighestLevel =
		M_Ground.GetLowest(M_Ground.Bottom, StepCentre - HalfStep, StepCentre + HalfStep) + LargestStepGap;
	InOutLimits.StepGroundSum += M_Ground.GetValue(M_Ground.Centre, StepCentre);
	if (StepCount == 1)
	{
		// The first step has the level of the foot pool, whatever the rise.
		return LowestLevel <= FootBed && FootBed <= HighestLevel;
	}
	const int32 RiseCount = StepCount - 1;
	InOutLimits.Smallest = FMath::Max(InOutLimits.Smallest, (LowestLevel - FootBed) / RiseCount);
	InOutLimits.Largest = FMath::Min(InOutLimits.Largest, (HighestLevel - FootBed) / RiseCount);
	return InOutLimits.Smallest <= InOutLimits.Largest;
}

void FForgeMeltStairSearch::TryHead(
	const double LineStart, const double FootBed, const int32 StepCount, FRiseLimits Limits)
{
	using namespace ForgeMeltRouteRules;
	using namespace ForgeMeltRouteStairsPrivate;
	const double LineEnd = LineStart + ForgeMeltRoute::GetStairLength(StepCount);
	if (M_Settings.IgnoredRule != EForgeMeltIgnoredRule::PoolRoom)
	{
		const double PoolGround = M_Ground.GetHighest(
			M_Ground.Top, LineEnd - ForgeMeltKit::PoolRadius - ForgeMeltKit::StairHeadLength,
			LineEnd + ForgeMeltKit::PoolRadius);
		Limits.Smallest = FMath::Max(Limits.Smallest, (PoolGround - FlowAllowance - FootBed) / StepCount);
	}
	const double HeadGround = M_Ground.GetValue(M_Ground.Centre, LineEnd);
	Limits.Largest = FMath::Min(Limits.Largest, (HeadGround + LargestStepGap - FootBed) / StepCount);
	if (Limits.Smallest > Limits.Largest)
	{
		return;
	}
	double LookEnd = FMath::Max(LineEnd, M_BlockDistance) + LookAhead;
	if (M_Settings.bClimbsToEnd && M_Ground.Length - LookEnd < GetTailLength())
	{
		LookEnd = M_Ground.Length;
	}
	const double GroundAhead = M_Ground.GetHighest(M_Ground.Top, LineEnd, FMath::Max(LineEnd, LookEnd));
	FForgeMeltStairPlace Place;
	Place.LineStart = LineStart;
	Place.LineEnd = LineEnd;
	Place.StepCount = StepCount;
	Place.FootBed = FootBed;
	Place.HeadBed = FootBed + StepCount *
		FMath::Clamp((GroundAhead - FootBed) / StepCount, Limits.Smallest, Limits.Largest);
	// A deep dip between the stair and the hill takes the metal down again.
	const double CarriedBed = LineEnd < M_BlockDistance
		                          ? FMath::Min(Place.HeadBed, ForgeMeltRules::LargestPierHeight +
		                                       M_Ground.GetLowest(M_Ground.Centre, LineEnd, M_BlockDistance))
		                          : Place.HeadBed;
	Place.bSolvesHill = GroundAhead - FlowAllowance <= CarriedBed + SameSpot;
	Place.bIsNearHill = M_BlockDistance - LineStart <= NearStepBack;
	SetCost(Limits, Place);
	M_Places.Add(Place);
}

void FForgeMeltStairSearch::SetCost(const FRiseLimits& Limits, FForgeMeltStairPlace& InOutPlace) const
{
	using namespace ForgeMeltRouteStairsPrivate;
	const double Climb = InOutPlace.HeadBed - InOutPlace.FootBed;
	// Step i of N, from 0, lies at foot + climb * i / N; this is the sum over all steps.
	const double StepLevelSum = InOutPlace.StepCount * InOutPlace.FootBed + Climb * (InOutPlace.StepCount - 1) * 0.5;
	const double HeadGap = InOutPlace.HeadBed - M_Ground.GetValue(M_Ground.Centre, InOutPlace.LineEnd);
	InOutPlace.Cost = ForgeMeltRoute::GetStairLength(InOutPlace.StepCount) +
		StepGapCost * FMath::Abs(StepLevelSum - Limits.StepGroundSum) + HeadGapCost * FMath::Abs(HeadGap) +
		StepBackCost * FMath::Max(0.0, M_BlockDistance - InOutPlace.LineStart);
	if (InOutPlace.bSolvesHill)
	{
		return;
	}
	// Part of a long hill: what counts is the price of every centimetre climbed.
	InOutPlace.Cost = (InOutPlace.Cost + StairCost) / FMath::Max(Climb, 1.0);
	if (M_Settings.bClimbsToEnd && M_Ground.Length - InOutPlace.LineEnd < GetTailLength())
	{
		InOutPlace.Cost *= NoRoomAfterFactor;
	}
}

const FForgeMeltStairPlace* FForgeMeltStairSearch::PickCheapest() const
{
	bool bAnySolves = false;
	bool bAnyNearSolves = false;
	for (const FForgeMeltStairPlace& Place : M_Places)
	{
		bAnySolves |= Place.bSolvesHill;
		bAnyNearSolves |= Place.bSolvesHill && Place.bIsNearHill;
	}
	const auto GetIsInChoice = [bAnySolves, bAnyNearSolves](const FForgeMeltStairPlace& Place)
	{
		return (Place.bSolvesHill || not bAnySolves) && (Place.bIsNearHill || not bAnyNearSolves);
	};
	double FirstEnd = TNumericLimits<double>::Max();
	for (const FForgeMeltStairPlace& Place : M_Places)
	{
		FirstEnd = GetIsInChoice(Place) ? FMath::Min(FirstEnd, Place.LineEnd) : FirstEnd;
	}
	const FForgeMeltStairPlace* Cheapest = nullptr;
	for (const FForgeMeltStairPlace& Place : M_Places)
	{
		const bool bIsTooFar = bAnySolves && Place.LineEnd > FirstEnd + ForgeMeltRouteStairsPrivate::SettleLength;
		if (not GetIsInChoice(Place) || bIsTooFar)
		{
			continue;
		}
		// The first one wins a draw, so that rounding does not decide.
		if (not Cheapest || Place.Cost < Cheapest->Cost - ForgeMeltRouteRules::SameSpot)
		{
			Cheapest = &Place;
		}
	}
	return Cheapest;
}
