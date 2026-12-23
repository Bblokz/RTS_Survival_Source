// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailCurve.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailTypes.h"

/** @brief How a line is made into track. */
struct FShieldRailSmoothing
{
	// The yaw in which the track has to leave its start and arrive at its end, in radians; unset leaves it free.
	TOptional<double> StartYaw;
	TOptional<double> EndYaw;
	// Shortest straight at a fixed end.
	double StartLead = 0.0;
	double EndLead = 0.0;
	// Bends are made this wide where there is room.
	double PreferredRadius = 2400.0;
	// How far the track may stray from a hand-drawn line; zero keeps every corner that is given.
	double LineTolerance = 150.0;
};

/** @brief A track that is being placed: everything a preview needs. */
struct FShieldRailTrackPlan
{
	EShieldRailRefusal Refusal = EShieldRailRefusal::None;
	// Which parts of the curve are to blame, when that is known.
	TArray<FShieldRailFailure> Failures;
	FShieldRailCurve Curve;
	FShieldRailJoin StartJoin;
	FShieldRailJoin EndJoin;
	// There is no way past something: the track ends in the open before it.
	bool bStopsAtObstacle = false;
	// The network with the track in it, and the track's id there; only when it is not refused.
	FShieldRailNetwork Network;
	int32 TrackId = INDEX_NONE;

	bool GetIsAllowed() const { return Refusal == EShieldRailRefusal::None; }
};

namespace ShieldRailPaths
{
	/**
	 * @brief Turns a line of points into straights and arcs that keep to the smallest radius.
	 * @param Points A freehand or given line; at least two different points.
	 * @param Smoothing Fixed directions at the ends and how closely to follow the line.
	 * @param OutCurve The centre line on the ground plan, also when bends in it are too tight.
	 * @param OutFailures Bends that are too tight, or one entry when the line is too short.
	 * @return Whether there is a curve at all.
	 */
	bool MakeSmoothCurve(
		const TArray<FVector2D>& Points, const FShieldRailSmoothing& Smoothing, FShieldRailCurve& OutCurve,
		TArray<FShieldRailFailure>& OutFailures);

	/**
	 * @brief Gives a curve its heights: on or above the ground, never steeper than allowed.
	 * @param Terrain Where the ground comes from.
	 * @param StartHeight Height the start has to have; unset follows the ground.
	 * @param EndHeight The same for the end.
	 * @param InOutCurve The curve that gets the height profile.
	 * @param OutFailures Gets the parts where that takes too high an embankment.
	 */
	void SetHeights(
		const FShieldRailTerrain& Terrain, const TOptional<double>& StartHeight, const TOptional<double>& EndHeight,
		FShieldRailCurve& InOutCurve, TArray<FShieldRailFailure>& OutFailures);

	/** Adds the parts of a curve that come nearer to an area than the clearance. */
	void FindBlockedParts(
		const FShieldRailCurve& Curve, const TArray<FShieldRailObstacle>& BlockedAreas, double Clearance,
		TArray<FShieldRailFailure>& OutFailures);

	// Rails and sleepers of a junction's bends have to be clear; its gravel may touch a platform at a loop's corner.
	constexpr double BendClearance = ShieldRailKit::SleeperLength * 0.5 + 10.0;

	/** @return Whether the bends of the junctions that a track makes are clear of obstacles. */
	bool GetDoJunctionBendsFit(
		const FShieldRailNetwork& Network, int32 TrackId, const TArray<FShieldRailObstacle>& BlockedAreas);

	/** Joins failures of the same kind that follow on. */
	void MergeFailures(TArray<FShieldRailFailure>& InOutFailures);

	/**
	 * @brief Everything for a track dragged by the player: joins its ends to track near them, smooths it and tries it.
	 * The track goes round whatever is in its way and keeps to the dragged line elsewhere. A join that is blocked slides
	 * along its track, and an end that was dragged onto an obstacle stops before it. When there is no way past something the
	 * track ends there; it is only refused when nothing useful is left.
	 * From an open end on a platform it runs straight on over that platform, so that an island can get a second entry.
	 * @param Network The network as it is.
	 * @param Points The dragged line.
	 * @param Terrain Ground and blocked areas, the platforms included.
	 * @param SnapDistance How far from track an end still joins it; zero never joins.
	 */
	FShieldRailTrackPlan PlanDraggedTrack(
		const FShieldRailNetwork& Network, const TArray<FVector2D>& Points, const FShieldRailTerrain& Terrain,
		double SnapDistance);
}
