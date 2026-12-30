// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTypes.h"

/**
 * The track over which goods come in from outside the map: from a tunnel at the map's edge to the inner end of a building's spur.
 * It lies in the network of the base, so that it is hit, cut and repaired like all track, but no car of the base uses it.
 */
namespace ShieldRailSupplyRoute
{
	// The first part of the track lies in the tunnel.
	constexpr double LengthInTunnel = 1100.0;
	// Of the ground that the tunnel takes, from its mouth and from the track.
	constexpr double TunnelDepth = 1500.0;
	constexpr double TunnelHalfWidth = 900.0;
	// Where a base has no map round it, as in tests.
	constexpr double DefaultMapHalfSize = 25000.0;

	/** @return The supply track of a region; null without one. */
	const FShieldRailTrack* Find(const FShieldRailNetwork& Network, const FShieldRailRegion& Region);

	/** @return A join with the one open end at a point; free when there is none. */
	FShieldRailJoin FindOpenEnd(const FShieldRailNetwork& Network, const FVector2D& Point);

	/** Removes the supply track of regions that are gone. */
	void RemoveLoose(const TArray<FShieldRailRegion>& Regions, FShieldRailNetwork& InOutNetwork);

	/**
	 * @brief Lays the supply track of a region that has its spur or link already.
	 * It goes to the edge of the map; where it cannot get there it ends as near to it as it gets.
	 * @param Region The region.
	 * @param AllRegions Every platform of the base, this one included.
	 * @param Terrain The ground with the platforms, and what stands on the whole map.
	 * @param InOutNetwork Gets the track.
	 * @return None, or why there is no room for it.
	 */
	EShieldRailRefusal Lay(
		const FShieldRailRegion& Region, const TArray<FShieldRailRegion>& AllRegions, const FShieldRailTerrain& Terrain,
		FShieldRailNetwork& InOutNetwork);
}
