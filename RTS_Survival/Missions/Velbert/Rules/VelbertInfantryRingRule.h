// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** What the mission knows of one soldier when it decides about his ring. */
struct FVelbertSoldierFacts
{
	int32 Owner = INDEX_NONE;
	bool bIsAlive = false;
	// In a vehicle, a building or a bunker: that thing is easy to find, and a ring would lie on its floor or roof.
	bool bIsSeated = false;
};

/** What holds for all soldiers at the same time. */
struct FVelbertInfantryRingSwitches
{
	// The number of the player who looks at the screen.
	int32 Viewer = INDEX_NONE;
	// DA_Velbert_Tuning, World.bShowsInfantryRings.
	bool bIsOn = false;
	// The player's own option shows a ring under every unit that is not selected. It goes first, with its own look.
	bool bIsPlayersOptionOn = false;
};

/** @brief Decides which soldiers get the mission's quiet ring while they are not selected. */
struct FVelbertInfantryRingRule
{
	static bool GetHasRing(const FVelbertSoldierFacts& Soldier, const FVelbertInfantryRingSwitches& Switches)
	{
		const bool bIsWanted = Switches.bIsOn && not Switches.bIsPlayersOptionOn;
		const bool bIsOwn = Soldier.Owner != INDEX_NONE && Soldier.Owner == Switches.Viewer;
		return bIsWanted && bIsOwn && Soldier.bIsAlive && not Soldier.bIsSeated;
	}
};
