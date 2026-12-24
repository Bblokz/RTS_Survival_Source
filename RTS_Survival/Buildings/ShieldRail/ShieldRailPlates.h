// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailTypes.h"

/** @brief Where a new plate goes when it is held near an island. */
struct FShieldRailPlateSnap
{
	bool bIsSnapped = false;
	// The plate against the island; as it was held when it does not snap.
	FShieldRailRegion Region;
	// The plate it lies against.
	int32 NeighbourId = INDEX_NONE;
	// Why it does not snap although an island is within reach.
	EShieldRailRefusal Refusal = EShieldRailRefusal::None;
};

/**
 * The plates of an island: every building brings its own, and plates whose concrete touches are one island that shares its
 * track entries. The HQ's group follows other rules, see ShieldRailLoopOutline.
 */
namespace ShieldRailPlates
{
	// Starting values.
	constexpr double SnapDistance = 1000.0;
	constexpr double SmallestSharedEdge = 800.0;
	// Two buildings on one entry; a proposal that is still to be confirmed.
	constexpr int32 LargestPlateCount = 2;

	/**
	 * @brief Lays a new plate against the nearest free side of an island, turned to the nearest quarter turn. It slides along
	 * that side with the cursor, and is drawn to the middle and to where the edges line up.
	 * @param Held The plate as the player holds it; its id must differ from all others.
	 * @param Regions The regions that are there.
	 * @param Terrain Blocked areas, without the platforms.
	 * @param Network The track that is there; a plate never covers it.
	 */
	FShieldRailPlateSnap SnapPlate(
		const FShieldRailRegion& Held, const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain,
		const FShieldRailNetwork& Network);
}
