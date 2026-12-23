// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Ground plan helpers. Yaw is in radians; "right" is the +Y side of something that faces +X, as in the engine. */
namespace ShieldRailMath
{
	FVector2D GetDirection(double Yaw);
	FVector2D GetRight(double Yaw);
	double GetYaw(const FVector2D& Direction);
	/** @return The angle brought into -Pi to Pi. */
	double WrapAngle(double Angle);
	double GetDistanceToStretch(const FVector2D& Point, const FVector2D& Start, const FVector2D& End);
	bool GetDoStretchesCross(
		const FVector2D& FirstStart, const FVector2D& FirstEnd, const FVector2D& SecondStart, const FVector2D& SecondEnd);
}

/** @brief A straight or an arc of a centre line on the ground plan. */
struct FShieldRailSegment
{
	FVector2D Start = FVector2D::ZeroVector;
	double Yaw = 0.0;
	double Length = 0.0;
	// One over the radius; positive turns to the right. Zero for a straight.
	double Curvature = 0.0;

	bool GetIsBend() const;
	FVector2D GetPoint(double Distance) const;
	double GetYawAt(const double Distance) const { return Yaw + Curvature * Distance; }
	FVector2D GetArcCentre() const;
	FShieldRailSegment GetPart(double From, double To) const;
	FShieldRailSegment GetReversed() const;
	/** @return The same line moved sideways, as a rail lies beside the centre line. */
	FShieldRailSegment GetOffsetToRight(double Offset) const;
	double GetNearestDistance(const FVector2D& Point) const;

	static FShieldRailSegment MakeStraight(const FVector2D& From, const FVector2D& To);
	/** @return The arc that leaves a point along a yaw and ends on another point. */
	static FShieldRailSegment MakeArcTo(const FVector2D& From, double StartYaw, const FVector2D& To);
};

/** @brief Height of a centre line at one distance, with the ground under it. Linear between two knots. */
struct FShieldRailHeightKnot
{
	double Distance = 0.0;
	double Height = 0.0;
	double Ground = 0.0;
};

/** @brief Where two curves meet, as a distance along each. */
struct FShieldRailCurveCrossing
{
	double FirstDistance = 0.0;
	double SecondDistance = 0.0;
};

/**
 * @brief The centre line of a piece of track: straights and arcs that follow on smoothly, and a height profile.
 * Splitting and joining it does not move any point of it, which the layout relies on.
 */
struct FShieldRailCurve
{
	TArray<FShieldRailSegment> Segments;
	TArray<FShieldRailHeightKnot> Knots;

	static FShieldRailCurve MakeStraight(const FVector2D& From, const FVector2D& To, double Height = 0.0);

	double GetLength() const;
	FVector2D GetPoint(double Distance) const;
	double GetYawAt(double Distance) const;
	double GetCurvatureAt(double Distance) const;
	double GetHeight(double Distance) const;
	double GetGround(double Distance) const;
	FVector GetLocation(double Distance) const;
	/** @return The direction of the track with its slope. */
	FVector GetDirection3D(double Distance) const;
	/** @return One over the largest curvature; a very large number for a straight. */
	double GetSmallestRadius() const;

	FShieldRailCurve GetPart(double From, double To) const;
	FShieldRailCurve GetReversed() const;
	FShieldRailCurve GetOffsetToRight(double Offset) const;
	/** Adds a curve that starts where this one ends. */
	void Append(const FShieldRailCurve& Next);
	/** Makes one line again of a straight or an arc that was split before. */
	void MergeSplitSegments();
	/** @return The distance along the curve of its point nearest to Point. */
	double GetNearestDistance(const FVector2D& Point, double& OutGap) const;
	double GetGapTo(const FVector2D& Point) const;
	/** Brings the track to a height at one spot and fades that change out over FallOff on both sides. */
	void PinHeight(double Distance, double Height, double FallOff);

	/** @return Every point where the curves meet, ordered along the first. */
	static TArray<FShieldRailCurveCrossing> GetCrossings(const FShieldRailCurve& First, const FShieldRailCurve& Second);
	static bool GetDoSegmentsMeet(const FShieldRailSegment& First, const FShieldRailSegment& Second);

	/**
	 * @brief Joins two poses with one or two arcs of about the same length; a junction's bends are made with it, so
	 * that they also fit on arms that are bends themselves.
	 * @return Whether there is such a curve; it may still be tighter than allowed.
	 */
	static bool MakeBiarc(
		const FVector2D& From, double FromYaw, const FVector2D& To, double ToYaw, FShieldRailCurve& OutCurve);

private:
	int32 FindSegment(double& InOutDistance) const;
	FShieldRailHeightKnot GetKnotAt(double Distance) const;
	void InsertKnot(double Distance);
};
