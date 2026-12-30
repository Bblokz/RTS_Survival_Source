// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The clock of a looping VAT mesh, see BxpVatLoopPrimitiveData::ClockIndex: 0 or more is the world time at which the loop
 * began, below 0 it stands still at phase -1 - clock. These stop and start a loop without a jump.
 */
namespace ShieldRailWorksClock
{
	/** @return Where in the loop it is, from 0 to 1. */
	RTS_SURVIVAL_API float GetPhase(float Clock, double Now, float LoopSeconds);
	/** @return The clock that holds the loop where it is now. */
	RTS_SURVIVAL_API float Stop(float Clock, double Now, float LoopSeconds);
	/** @return The clock with which it goes on from there. */
	RTS_SURVIVAL_API float Run(float Clock, double Now, float LoopSeconds);
}
