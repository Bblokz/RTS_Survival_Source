// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTravel.h"
#include "ShieldRailTypes.h"

struct FShieldRailTrack;

/**
 * The track out of the HQ's hall: straight from the back of the hall through the door to the middle of the HQ's front side,
 * where it joins the loop. Cranes and gun cars come out over it. It belongs to the HQ, so nobody pays for it.
 * The sizes are those of SM_ShieldRail_ShedHQ, in the axes of the HQ's platform: +X is the front.
 */
namespace ShieldRailExit
{
	constexpr double InnerEnd = -1550.0;
	// Where a new car stands: clear of the buffer stop.
	constexpr double CarPlace = -1000.0;
	constexpr double DoorLine = 1180.0;
	// The floor of the hall ends here and the bends to the loop begin.
	constexpr double FloorEnd = 1250.0;
	// A car whose middle is this far out has its end clear of the door.
	constexpr double ClearOfDoor = 1950.0;
	constexpr double HalfWidth = 350.0;
	// The kerb leaves this much open for the exit and both its bends.
	constexpr double KerbGapHalfWidth = 700.0;

	const FShieldRailTrack* Find(const FShieldRailNetwork& Network);
	/** @return Whether a platform there would stand before the door of the HQ. */
	bool GetIsBlockedBy(const FShieldRailRegion& HQ, const FShieldRailRegion& Region);
	/** Lays the exit when the front side of the loop is there, and takes it away when that side is gone. */
	void Update(const FShieldRailRegion& HQ, const FShieldRailTerrain& Terrain, FShieldRailNetwork& InOutNetwork);
	/** @return Where a new car can start; not valid while the exit is not laid or is cut. */
	FShieldRailSpot FindCarSpot(const FShieldRailNetwork& Network);
	/** @return Whether a car with its middle there is in the hall or in the door. */
	bool GetIsInHall(const FShieldRailRegion& HQ, const FVector2D& Point);
}
