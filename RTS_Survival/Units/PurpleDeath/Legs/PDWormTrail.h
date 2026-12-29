// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** A place on the way of a worm. */
struct FPDWormPoint
{
	FVector Position = FVector::ZeroVector;
	// The side of the body that is up at this place.
	FVector Up = FVector::UpVector;
	// Along the way, in cm.
	double Distance = 0.0;
};

/**
 * @brief The way that a worm has made. Its body lies on it like a train on rails: what is laid never moves again, so the
 * skin does not slide sideways through the ground. Either end can be led on.
 */
class RTS_SURVIVAL_API FPDWormTrail
{
public:
	// Finer than any bend, coarser than a frame of slow crawling.
	static constexpr double Step = 10.0;

	void Clear() { M_Points.Reset(); }
	/** Lays a straight way that ends at Head. */
	void Lay(const FVector& Head, const FVector& Direction, double Length);
	/** Leads the end at the head on. */
	void MoveHead(const FVector& Position);
	/** Leads the end at the tail on, when the worm crawls backwards. */
	void MoveTail(const FVector& Position);
	/** Forgets what lies behind the tail. */
	void TrimTail(double LongestWay);
	/** Forgets what lies before this distance on the side of the head. */
	void CutHead(double Distance);
	void Append(const TArray<FPDWormPoint>& Points);

	const TArray<FPDWormPoint>& GetPoints() const { return M_Points; }
	double GetLength() const;
	const FPDWormPoint& GetHead() const { return M_Points.Last(); }
	FPDWormPoint GetAt(double Distance) const;
	/** @return Distance along the way where it comes nearest to a place, looked for within Length of the head. */
	double GetNearest(const FVector& Place, double Length) const;
	FVector GetHeadDirection() const;
	FVector GetTailDirection() const;

	/**
	 * @brief Carries the up side on along a way, and turns it slowly back to the sky.
	 * @param Up Up side at the last place.
	 * @param Direction Of the way here.
	 * @param Way Since the last place, in cm.
	 * @return Up side here, square to the way.
	 */
	static FVector CarryUp(const FVector& Up, const FVector& Direction, double Way);

private:
	TArray<FPDWormPoint> M_Points;

	static FVector GetDirection(const FVector& From, const FVector& To, const FVector& Otherwise);
};
