// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltRouteGround.h"

FForgeMeltRouteGround::FForgeMeltRouteGround(const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain)
{
	SampleCentre(Curve, Terrain);
	SampleSides(Curve, Terrain);
	SmoothCentre();
}

void FForgeMeltRouteGround::SampleCentre(const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain)
{
	using namespace ForgeMeltRouteRules;
	// A last step shorter than this is joined to the one before it.
	constexpr double ShortestLastStep = 1.0;
	Length = Curve.GetLength();
	EndIndex = FMath::Max(1, FMath::FloorToInt32((Length - ShortestLastStep) / StationStep) + 1);
	const int32 PastEndCount = FMath::RoundToInt32(SampledPastEnd / StationStep);
	Distances.Reserve(EndIndex + 1 + PastEndCount);
	Centre.Reserve(EndIndex + 1 + PastEndCount);
	for (int32 StationIndex = 0; StationIndex <= EndIndex; ++StationIndex)
	{
		Distances.Add(StationIndex == EndIndex ? Length : StationIndex * StationStep);
		Centre.Add(Terrain.GetGroundHeight(Curve.GetPoint(Distances.Last())));
	}
	const FVector2D EndPoint = Curve.GetPoint(Length);
	const FVector2D EndDirection = ForgeMeltMath::GetDirection(Curve.GetYawAt(Length));
	for (int32 StepIndex = 1; StepIndex <= PastEndCount; ++StepIndex)
	{
		const double PastEnd = StepIndex * StationStep;
		Distances.Add(Length + PastEnd);
		Centre.Add(Terrain.GetGroundHeight(EndPoint + EndDirection * PastEnd));
	}
}

void FForgeMeltRouteGround::SampleSides(const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain)
{
	using namespace ForgeMeltRouteRules;
	// Heights against the centre: a cliff across the line then does not leak to the stations before it.
	TArray<double> Higher;
	TArray<double> Lower;
	Higher.SetNumZeroed(Distances.Num());
	Lower.SetNumZeroed(Distances.Num());
	int32 PreviousIndex = INDEX_NONE;
	for (int32 StationIndex = 0; StationIndex <= EndIndex; ++StationIndex)
	{
		if (StationIndex % StationsPerSide != 0 && StationIndex != EndIndex)
		{
			continue;
		}
		const double Distance = Distances[StationIndex];
		const FVector2D Point = Curve.GetPoint(Distance);
		const FVector2D Aside = ForgeMeltMath::GetRight(Curve.GetYawAt(Distance)) * ForgeMeltKit::FoundationHalfWidth;
		const double Right = Terrain.GetGroundHeight(Point + Aside) - Centre[StationIndex];
		const double Left = Terrain.GetGroundHeight(Point - Aside) - Centre[StationIndex];
		Higher[StationIndex] = FMath::Max(Right, Left);
		Lower[StationIndex] = FMath::Min(Right, Left);
		for (int32 BetweenIndex = PreviousIndex + 1; PreviousIndex != INDEX_NONE && BetweenIndex < StationIndex; ++BetweenIndex)
		{
			const double Alpha = (Distances[BetweenIndex] - Distances[PreviousIndex]) / (Distance - Distances[PreviousIndex]);
			Higher[BetweenIndex] = FMath::Lerp(Higher[PreviousIndex], Higher[StationIndex], Alpha);
			Lower[BetweenIndex] = FMath::Lerp(Lower[PreviousIndex], Lower[StationIndex], Alpha);
		}
		PreviousIndex = StationIndex;
	}
	Top.Reserve(Distances.Num());
	StepTop.Reserve(Distances.Num());
	Bottom.Reserve(Distances.Num());
	for (int32 StationIndex = 0; StationIndex < Distances.Num(); ++StationIndex)
	{
		const int32 SideIndex = FMath::Min(StationIndex, EndIndex);
		Top.Add(Centre[StationIndex] + FMath::Max(0.0, Higher[SideIndex] - SideExtra));
		StepTop.Add(Centre[StationIndex] + FMath::Max(0.0, Higher[SideIndex]));
		Bottom.Add(Centre[StationIndex] + FMath::Min(0.0, Lower[SideIndex] + LargestStepSideGap - LargestStepGap));
	}
}

void FForgeMeltRouteGround::SmoothCentre()
{
	constexpr int32 StationsToEachSide = 3;
	const int32 LastIndex = Distances.Num() - 1;
	Smooth.Reserve(Distances.Num());
	for (int32 StationIndex = 0; StationIndex <= LastIndex; ++StationIndex)
	{
		// As far to both sides, so that a slope keeps its height at the ends.
		const int32 Reach = FMath::Min3(StationsToEachSide, StationIndex, LastIndex - StationIndex);
		double WeightedSum = 0.0;
		double WeightSum = 0.0;
		for (int32 NearIndex = StationIndex - Reach; NearIndex <= StationIndex + Reach; ++NearIndex)
		{
			const double Weight = Reach + 1 - FMath::Abs(NearIndex - StationIndex);
			WeightedSum += Centre[NearIndex] * Weight;
			WeightSum += Weight;
		}
		Smooth.Add(FMath::Max(WeightedSum / WeightSum, StepTop[StationIndex] - ForgeMeltRouteRules::WantedSink));
	}
}

int32 FForgeMeltRouteGround::GetIndexBefore(const double Distance) const
{
	const int32 StepIndex = FMath::FloorToInt32(FMath::Max(Distance, 0.0) / ForgeMeltRouteRules::StationStep);
	int32 StationIndex = FMath::Min(StepIndex, EndIndex - 1);
	while (StationIndex + 2 < Distances.Num() && Distances[StationIndex + 1] <= Distance)
	{
		++StationIndex;
	}
	return StationIndex;
}

int32 FForgeMeltRouteGround::GetIndexAfter(const double Distance) const
{
	const int32 StationIndex = GetIndexBefore(Distance);
	return Distances[StationIndex] >= Distance - ForgeMeltRouteRules::SameSpot ? StationIndex : StationIndex + 1;
}

double FForgeMeltRouteGround::GetValue(const TArray<double>& Values, const double Distance) const
{
	const int32 StationIndex = GetIndexBefore(Distance);
	const double Step = FMath::Max(Distances[StationIndex + 1] - Distances[StationIndex], UE_DOUBLE_SMALL_NUMBER);
	const double Alpha = FMath::Clamp((Distance - Distances[StationIndex]) / Step, 0.0, 1.0);
	return FMath::Lerp(Values[StationIndex], Values[StationIndex + 1], Alpha);
}

double FForgeMeltRouteGround::GetHighest(const TArray<double>& Values, const double From, const double To) const
{
	const double Start = FMath::Max(From, 0.0);
	double Highest = FMath::Max(GetValue(Values, Start), GetValue(Values, To));
	for (int32 Index = GetIndexBefore(Start) + 1; Index < Distances.Num() && Distances[Index] < To; ++Index)
	{
		Highest = FMath::Max(Highest, Values[Index]);
	}
	return Highest;
}

double FForgeMeltRouteGround::GetLowest(const TArray<double>& Values, const double From, const double To) const
{
	const double Start = FMath::Max(From, 0.0);
	double Lowest = FMath::Min(GetValue(Values, Start), GetValue(Values, To));
	for (int32 Index = GetIndexBefore(Start) + 1; Index < Distances.Num() && Distances[Index] < To; ++Index)
	{
		Lowest = FMath::Min(Lowest, Values[Index]);
	}
	return Lowest;
}
