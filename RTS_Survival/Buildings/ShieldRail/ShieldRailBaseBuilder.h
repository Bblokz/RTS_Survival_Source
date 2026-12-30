// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailTypes.h"

/** @brief What a region got. */
struct FShieldRailRegionReport
{
	int32 RegionId = INDEX_NONE;
	int32 LoopSideCount = 0;
	// Why each side that was left out is not there.
	TArray<EShieldRailRefusal> DroppedSides;
	// Cuts count: a region behind a cut has no route.
	bool bIsLinkedToHQ = false;
	// Why it has no link, when none could be laid.
	EShieldRailRefusal LinkRefusal = EShieldRailRefusal::None;
};

/** @brief A base with its track, ready for a preview or to replace the real network with. */
struct FShieldRailBaseResult
{
	FShieldRailNetwork Network;
	// Track that was not there before; its length is what the player pays for.
	TArray<int32> NewTrackIds;
	TArray<FShieldRailRegionReport> Regions;
	// How many ways the island of the route choice could be linked; zero when it needs no link.
	int32 RouteCount = 0;
	// Regions that should have track from the edge of the map and got none.
	TArray<int32> RegionsWithoutSupplyLine;

	double GetNewTrackLength() const;
	const FShieldRailRegionReport* FindRegion(int32 RegionId) const;
};

/** @brief Which way the link of one island goes, when there are more. */
struct FShieldRailRouteChoice
{
	// A region of the island; none takes the best route everywhere.
	int32 RegionId = INDEX_NONE;
	// Zero is the best; past the last it starts over.
	int32 RouteIndex = 0;
	// How many routes to look for. One is much quicker, for while the mouse moves.
	int32 WantedCount = 1;
};

namespace ShieldRailBaseBuilder
{
	/**
	 * @brief Brings the network in line with the regions of a base: a loop round the HQ's group, and a link for every island
	 * that has none. Plates whose concrete touches are one island: one entry serves all of them.
	 * Calling it again with the result changes nothing, and track that still fits is left as it is.
	 * @param Regions All regions, one of them the HQ, with fixed ids; a new region gets the highest id.
	 * @param Terrain Ground and blocked areas, without the platforms.
	 * @param Network The network as it is.
	 * @param Choice Which route a new island takes.
	 */
	FShieldRailBaseResult UpdateBase(
		const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain, const FShieldRailNetwork& Network,
		const FShieldRailRouteChoice& Choice = FShieldRailRouteChoice());
}
