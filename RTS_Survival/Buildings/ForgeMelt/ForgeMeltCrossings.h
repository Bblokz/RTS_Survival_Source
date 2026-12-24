// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltNetwork.h"
#include "ForgeMeltTypes.h"

struct FForgeMeltCrossingResult
{
	int32 LidCount = 0;
	bool bClosesLastWay = false;
	FVector2D ClosedWayLocation = FVector2D::ZeroVector;
};

/** @brief A part of a channel that nothing can cross, along the channel. */
struct FForgeMeltBarrier
{
	int32 ChannelId = INDEX_NONE;
	double StartDistance = 0.0;
	double EndDistance = 0.0;
};

namespace ForgeMeltCrossings
{
	/**
	 * @brief Puts lids on new channels where a road crosses them and where they would cut off ground that vehicles could reach
	 * before, or only leave a very long way round.
	 * @param Before The network without the new channels.
	 * @param NewChannelIds The channels that may get lids.
	 * @param InOutNetwork The network with them.
	 */
	FForgeMeltCrossingResult AddLids(
		const FForgeMeltNetwork& Before, const TArray<int32>& NewChannelIds, const FForgeMeltTerrain& Terrain,
		FForgeMeltNetwork& InOutNetwork);

	/** @return Everything that blocks the ground: channels without their lids, underpasses and destroyed parts, and stairs. */
	TArray<FForgeMeltBarrier> GetBarriers(const FForgeMeltNetwork& Network);
}
