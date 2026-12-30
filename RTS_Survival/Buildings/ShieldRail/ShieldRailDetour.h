// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailCurve.h"
#include "ShieldRailTypes.h"

class FShieldRailNetwork;

/** @brief Everything a detour keeps clear of, each with the distance the centre line has to keep. */
class FShieldRailClearances
{
public:
	void Add(const TArray<FShieldRailObstacle>& Obstacles, double Clearance);
	/**
	 * @brief Adds track that is there already, so that a detour does not run into it.
	 * What lies near the ends of the wanted curve is left out, because it may join there.
	 * @param bWithCrossed Whether track that the wanted curve crosses is in the way too.
	 */
	void AddTrack(const FShieldRailNetwork& Network, const FShieldRailCurve& Wanted, bool bWithCrossed = false);

	bool GetIsFree(const FVector2D& Point) const;
	/** @return How much more room there is at a point than needed; negative when it is not free. Never more than a bucket. */
	double GetSpareRoom(const FVector2D& Point) const;
	bool GetIsCurveFree(const FShieldRailCurve& Curve) const;
	/** @return The parts of a curve that are not free: X from, Y to. */
	TArray<FVector2D> GetBlockedParts(const FShieldRailCurve& Curve) const;
	/** @return The same things with a smaller clearance; those that would have none left are left out. */
	FShieldRailClearances GetShrunk(double Shrinkage) const;
	/** @return Only what a way of some length between two points can come near to. */
	FShieldRailClearances GetReachable(const FVector2D& From, const FVector2D& To, double LargestLength) const;

private:
	struct FEntry
	{
		FShieldRailObstacle Obstacle;
		double Clearance = 0.0;
	};

	// Things are looked up by square of the ground plan; each square also knows what lies up to one square away.
	static constexpr double BucketSize = 1000.0;

	TArray<FEntry> M_Entries;
	// Made when it is first asked for.
	mutable TMap<FIntPoint, TArray<int32>> M_Buckets;
	mutable bool bM_HasBuckets = false;

	/** @return The entries that have less than a bucket of spare room at a point, and some others; null when none have. */
	const TArray<int32>* FindEntriesNear(const FVector2D& Point) const;
	void MakeBuckets() const;
};

/** @brief What a detour may do to a curve. */
struct FShieldRailDetourRules
{
	// Lengths at the ends that stay as they are, for a junction or a platform.
	double StartLocked = 0.0;
	double EndLocked = 0.0;
	// An end in the open may also turn on the spot.
	bool bCanTurnStart = false;
	bool bCanTurnEnd = false;
	// A detour may be longer than what it replaces by this much, and by this part of it.
	double LargestExtraLength = 6000.0;
	double LargestExtraShare = 0.6;
};

/** Bends track round whatever is in its way, with bends that are never tighter than the smallest radius. */
namespace ShieldRailDetour
{
	// The gravel stays this far from an obstacle on top of its own width.
	constexpr double Margin = 15.0;
	constexpr double Clearance = ShieldRailKit::BedHalfWidthAtGround + Margin;
	// Track that is joined halfway keeps this length straight for the junction's bends.
	constexpr double JunctionLock = ShieldRailKit::SmallestRadius + 50.0;

	/**
	 * @brief Leads a curve round everything that blocks it; the parts that are free stay as they are.
	 * @param Clearances What to keep clear of. The locked ends are not looked at.
	 * @param Rules What may be changed.
	 * @param InOutCurve The centre line on the ground plan. When there is no way round everything it still gets the
	 * detours up to the first thing that cannot be passed.
	 * @param OutFreeLength How far the curve is free from its start; its whole length when all of it is.
	 * @return Whether all of it is free.
	 */
	bool GoRound(
		const FShieldRailClearances& Clearances, const FShieldRailDetourRules& Rules, FShieldRailCurve& InOutCurve,
		double& OutFreeLength);

	/**
	 * @brief Finds a short way between two poses.
	 * @param FromYaws The directions in which it may leave, the wanted one first.
	 * @param ToYaws The directions in which it may arrive, the wanted one first.
	 * @return Whether there is one no longer than the largest length.
	 */
	bool FindWay(
		const FShieldRailClearances& Clearances, const FVector2D& From, const TArray<double>& FromYaws,
		const FVector2D& To, const TArray<double>& ToYaws, double LargestLength, FShieldRailCurve& OutCurve);
}
