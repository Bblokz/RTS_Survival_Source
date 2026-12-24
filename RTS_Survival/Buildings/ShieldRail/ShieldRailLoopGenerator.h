// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailLoopPlanner.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailTypes.h"

/** @brief The network with loops, and what became of each side. */
struct FShieldRailLoopResult
{
	FShieldRailNetwork Network;
	TArray<int32> NewTrackIds;
	TArray<FShieldRailPlannedSide> Sides;
};

namespace ShieldRailLoopGenerator
{
	/**
	 * @brief Lays track round every group of touching regions and along the sides they share.
	 * Works on a network that already has loops: track that still fits the plan stays as it is, with its cuts; other loop
	 * track is replaced. Links and hand-laid track are never removed.
	 * @param Regions All regions that get a loop.
	 * @param Terrain Ground and blocked areas.
	 * @param Network The network as it is.
	 */
	FShieldRailLoopResult MakeLoops(
		const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain, const FShieldRailNetwork& Network);
}
