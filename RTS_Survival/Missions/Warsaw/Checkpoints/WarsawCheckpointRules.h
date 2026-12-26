// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

struct FWarsawCheckpoint;

/** Turns a checkpoint into the state the clock would have at that minute; no world needed. */
namespace WarsawCheckpointRules
{
	RTS_SURVIVAL_API FWarsawState MakeFreshState(const FWarsawNumbers& Numbers, int32 Seed);

	/**
	 * @brief Convoys sent, roads, raid pairs, probe, landing raid and late division follow from the clock, so a
	 * checkpoint cannot contradict it.
	 */
	RTS_SURVIVAL_API FWarsawState MakeState(const FWarsawNumbers& Numbers, const FWarsawCheckpoint& Checkpoint, int32 Seed);
}
