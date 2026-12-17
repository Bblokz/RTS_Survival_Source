// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

struct FNavPathPoint;

namespace RTSPathAdherence
{
	/** Where a location is relative to a path, seen from above. */
	struct FClosestPathPoint
	{
		// Distance from the location to the closest point on the path.
		float LateralCm = 0.f;
		// Length of the path from its first point to that closest point.
		float DistanceAlongCm = 0.f;
		// Direction of the path at the closest point; only set when bHasTangent.
		FVector2D Tangent = FVector2D::ZeroVector;
		bool bHasTangent = false;
		// The closest point itself.
		FVector2D Point = FVector2D::ZeroVector;
		// Index of the path point at which the segment of the closest point starts.
		int32 SegmentIndex = 0;
	};

	/**
	 * @brief A copy of a navigation path's points seen from above, with the length of the path up to every point.
	 * The measurement keeps one per unit, so the path a unit had can still be compared after it was re-planned.
	 */
	class FPathPolyline
	{
	public:
		/** @return A value that changes when the number of points or a point (in 2 cm steps, seen from above) changes. */
		static uint32 HashPathPoints(const TArray<FNavPathPoint>& PathPoints);

		void Assign(const TArray<FNavPathPoint>& PathPoints);
		void Reset();
		int32 Num() const { return M_Points.Num(); }
		/** @param PointIndex Must be a valid index: 0 up to Num() - 1. */
		const FVector2D& GetPoint(const int32 PointIndex) const { return M_Points[PointIndex]; }
		float GetLengthCm() const { return M_DistanceAtPoint.Num() > 0 ? M_DistanceAtPoint.Last() : 0.f; }

		/**
		 * @brief Finds the point of the path closest to a location, looking at every segment from a first one up to
		 * the end of the path. The part of the path the unit has left behind is not looked at: a unit that went
		 * past a point does not go back to it. Of two segments that are equally close the earlier one is taken.
		 * @param Location Where the unit is.
		 * @param FirstSegment Index of the point at which the first segment that is looked at starts.
		 * @param OutClosest The closest point.
		 * @return False when the path has no points.
		 */
		bool FindClosestPoint(const FVector2D& Location, int32 FirstSegment, FClosestPathPoint& OutClosest) const;

		/** @return Distance from a location to the straight line piece between two points, seen from above. */
		static float GetDistanceToSegment(const FVector2D& Location, const FVector2D& SegmentStart,
		                                  const FVector2D& SegmentEnd);

		/**
		 * @brief Compares this path with the part of an older path the unit had not driven yet.
		 * @param OldPath The path this one replaced.
		 * @param OldProgressCm How far along the old path the unit was.
		 * @param OutPointsCompared Points of this path without its first, which is where the unit stood.
		 * @param OutPointsShared How many of those are also points of the rest of the old path.
		 * @return Whether both paths end at the same point.
		 */
		bool CompareWithRemainderOf(const FPathPolyline& OldPath, float OldProgressCm, int32& OutPointsCompared,
		                            int32& OutPointsShared) const;

	private:
		// Most paths fit: no heap allocation for them.
		static constexpr int32 InlinePoints = 24;

		TArray<FVector2D, TInlineAllocator<InlinePoints>> M_Points;
		TArray<float, TInlineAllocator<InlinePoints>> M_DistanceAtPoint;
	};
}

#endif // RTS_WITH_MAP_TESTS
