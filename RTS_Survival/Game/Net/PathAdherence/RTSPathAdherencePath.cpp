// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPathAdherencePath.h"

#if RTS_WITH_MAP_TESTS

#include "AI/Navigation/NavigationTypes.h"

namespace RTSPathAdherencePrivate
{
	// The step the path points are assumed to be sent in.
	constexpr double PathPointStepCm = 2.0;
	// Two path points closer than this are the same point.
	constexpr double SamePointDistanceCm = 5.0;
	// A point of the old path this far behind the unit still counts as not driven yet.
	constexpr float RemainderSlackCm = 1.f;
}

namespace RTSPathAdherence
{
	uint32 FPathPolyline::HashPathPoints(const TArray<FNavPathPoint>& PathPoints)
	{
		using namespace RTSPathAdherencePrivate;
		uint32 Hash = GetTypeHash(PathPoints.Num());
		for (const FNavPathPoint& PathPoint : PathPoints)
		{
			const int64 StepsX = FMath::RoundToInt64(PathPoint.Location.X / PathPointStepCm);
			const int64 StepsY = FMath::RoundToInt64(PathPoint.Location.Y / PathPointStepCm);
			Hash = HashCombineFast(Hash, GetTypeHash(StepsX));
			Hash = HashCombineFast(Hash, GetTypeHash(StepsY));
		}
		return Hash;
	}

	void FPathPolyline::Assign(const TArray<FNavPathPoint>& PathPoints)
	{
		M_Points.Reset(PathPoints.Num());
		M_DistanceAtPoint.Reset(PathPoints.Num());
		float DistanceCm = 0.f;
		for (int32 PointIndex = 0; PointIndex < PathPoints.Num(); ++PointIndex)
		{
			const FVector2D Point(PathPoints[PointIndex].Location.X, PathPoints[PointIndex].Location.Y);
			if (PointIndex > 0)
			{
				DistanceCm += static_cast<float>(FVector2D::Distance(M_Points[PointIndex - 1], Point));
			}
			M_Points.Add(Point);
			M_DistanceAtPoint.Add(DistanceCm);
		}
	}

	void FPathPolyline::Reset()
	{
		M_Points.Reset();
		M_DistanceAtPoint.Reset();
	}

	bool FPathPolyline::FindClosestPoint(const FVector2D& Location, const int32 FirstSegment,
	                                     FClosestPathPoint& OutClosest) const
	{
		const int32 NumPoints = M_Points.Num();
		if (NumPoints == 0)
		{
			return false;
		}
		const int32 LastSegment = NumPoints - 2;
		const int32 FirstLooked = FMath::Clamp(FirstSegment, 0, FMath::Max(LastSegment, 0));

		// A path of one point, or only segments without length: the distance to the point itself.
		const int32 FallbackPoint = FMath::Clamp(FirstSegment, 0, NumPoints - 1);
		double BestDistanceSquared = FVector2D::DistSquared(Location, M_Points[FallbackPoint]);
		OutClosest.DistanceAlongCm = M_DistanceAtPoint[FallbackPoint];
		OutClosest.Tangent = FVector2D::ZeroVector;
		OutClosest.bHasTangent = false;
		OutClosest.Point = M_Points[FallbackPoint];
		OutClosest.SegmentIndex = FallbackPoint;
		bool bHasSegment = false;

		for (int32 Segment = FirstLooked; Segment <= LastSegment; ++Segment)
		{
			const FVector2D SegmentStart = M_Points[Segment];
			const FVector2D Along = M_Points[Segment + 1] - SegmentStart;
			const double LengthSquared = Along.SizeSquared();
			if (LengthSquared < KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const double Fraction = FMath::Clamp(FVector2D::DotProduct(Location - SegmentStart, Along) / LengthSquared,
			                                     0.0, 1.0);
			const double DistanceSquared = FVector2D::DistSquared(Location, SegmentStart + Along * Fraction);
			if (bHasSegment && DistanceSquared >= BestDistanceSquared)
			{
				continue;
			}
			const double Length = FMath::Sqrt(LengthSquared);
			bHasSegment = true;
			BestDistanceSquared = DistanceSquared;
			OutClosest.DistanceAlongCm = M_DistanceAtPoint[Segment] + static_cast<float>(Fraction * Length);
			OutClosest.Tangent = Along / Length;
			OutClosest.bHasTangent = true;
			OutClosest.Point = SegmentStart + Along * Fraction;
			OutClosest.SegmentIndex = Segment;
		}
		OutClosest.LateralCm = static_cast<float>(FMath::Sqrt(BestDistanceSquared));
		return true;
	}

	float FPathPolyline::GetDistanceToSegment(const FVector2D& Location, const FVector2D& SegmentStart,
	                                          const FVector2D& SegmentEnd)
	{
		const FVector2D Along = SegmentEnd - SegmentStart;
		const double LengthSquared = Along.SizeSquared();
		if (LengthSquared < KINDA_SMALL_NUMBER)
		{
			return static_cast<float>(FVector2D::Distance(Location, SegmentStart));
		}
		const double Fraction = FMath::Clamp(FVector2D::DotProduct(Location - SegmentStart, Along) / LengthSquared,
		                                     0.0, 1.0);
		return static_cast<float>(FVector2D::Distance(Location, SegmentStart + Along * Fraction));
	}

	bool FPathPolyline::CompareWithRemainderOf(const FPathPolyline& OldPath, const float OldProgressCm,
	                                           int32& OutPointsCompared, int32& OutPointsShared) const
	{
		using namespace RTSPathAdherencePrivate;
		OutPointsCompared = 0;
		OutPointsShared = 0;
		if (M_Points.Num() == 0 || OldPath.M_Points.Num() == 0)
		{
			return false;
		}
		constexpr double SamePointDistanceSquared = SamePointDistanceCm * SamePointDistanceCm;
		for (int32 PointIndex = 1; PointIndex < M_Points.Num(); ++PointIndex)
		{
			++OutPointsCompared;
			for (int32 OldIndex = 0; OldIndex < OldPath.M_Points.Num(); ++OldIndex)
			{
				const bool bIsAhead = OldPath.M_DistanceAtPoint[OldIndex] >= OldProgressCm - RemainderSlackCm;
				if (bIsAhead && FVector2D::DistSquared(M_Points[PointIndex], OldPath.M_Points[OldIndex])
					<= SamePointDistanceSquared)
				{
					++OutPointsShared;
					break;
				}
			}
		}
		return FVector2D::DistSquared(M_Points.Last(), OldPath.M_Points.Last()) <= SamePointDistanceSquared;
	}
}

#endif // RTS_WITH_MAP_TESTS
