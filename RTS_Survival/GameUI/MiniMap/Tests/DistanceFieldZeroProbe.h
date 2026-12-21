// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Temporary diagnostic (-DFZeroProbe): lists every primitive whose render-side instance transforms (what the distance
 * field scene inverts) have three zero axes, with the game-thread instance count next to it.
 */
struct FDistanceFieldZeroProbe
{
	static void Run(UWorld& World, const TCHAR* Stage);
};
