// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"

class UWorld;

namespace ShieldRailCoopChecks
{
	/** @return What this PC does not show of the HQ of a rail base and its bays; empty when all of it is there. */
	FString FindFault(const UWorld& World, int32 RailPlayer);
}

#endif
