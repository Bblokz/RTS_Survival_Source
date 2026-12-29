// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FVelbertCheckpoint;
struct FVelbertNumbers;
struct FVelbertState;

/** Turns the few things a checkpoint names into a whole state: what the clock knows is computed here. */
namespace VelbertCheckpointRules
{
	RTS_SURVIVAL_API FVelbertState MakeFreshState(const FVelbertNumbers& Numbers);
	RTS_SURVIVAL_API FVelbertState MakeState(const FVelbertNumbers& Numbers, const FVelbertCheckpoint& Checkpoint);
}
