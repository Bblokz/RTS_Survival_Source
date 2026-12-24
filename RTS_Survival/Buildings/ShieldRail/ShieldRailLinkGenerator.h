// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailTypes.h"

/** @brief What has to be linked to what. */
struct FShieldRailLinkRequest
{
	FShieldRailRegion Region;
	// The link starts on these nodes' track, for an island with a loop. Empty starts it on the platform itself.
	TArray<int32> StartNodeIds;
	// The link has to end on track of these nodes; empty takes any track.
	TArray<int32> TargetNodeIds;
	// Every platform there is; the link goes round them.
	TArray<FShieldRailRegion> AllRegions;
};

/** @brief One way to link an island, already tried on the network. */
struct FShieldRailLinkRoute
{
	FShieldRailNetwork Network;
	int32 TrackId = INDEX_NONE;
	FShieldRailCurve Curve;
	FShieldRailJoin Join;
	// How much of the curve lies on the island's plate; it starts there.
	double LengthOnPlatform = 0.0;
	// Length with the drawbacks added; lower is better.
	double Cost = 0.0;
};

namespace ShieldRailLinkGenerator
{
	constexpr int32 LargestRouteCount = 3;

	/**
	 * @brief Finds short, smooth ways from an island to the network, round blocked areas.
	 * On the plate the track runs along the edge that a second plate shares, or that has room for one, so that a crane on it
	 * reaches both.
	 * @param Network The network as it is.
	 * @param Request The island and what it may join.
	 * @param Terrain Ground and blocked areas.
	 * @param RouteCount How many clearly different routes to look for; a preview while dragging needs one.
	 * @param OutRoutes The routes, best first.
	 * @return None, or no route.
	 */
	EShieldRailRefusal FindRoutes(
		const FShieldRailNetwork& Network, const FShieldRailLinkRequest& Request, const FShieldRailTerrain& Terrain,
		int32 RouteCount, TArray<FShieldRailLinkRoute>& OutRoutes);
}
