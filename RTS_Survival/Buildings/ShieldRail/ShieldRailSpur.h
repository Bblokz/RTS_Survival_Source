// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTypes.h"

class FShieldRailNetwork;
struct FShieldRailTrack;

/**
 * The dead end in the plate of a heavy gun, for the car that brings its ammunition. Beside the loop it is a short track of its
 * own; on an island it is the first part of the link. It belongs to the plate, so nobody pays for it.
 */
namespace ShieldRailSpur
{
	// From the edge of the plate to the middle of the parked car, clear of the buffer stop.
	constexpr double CarPlace = 590.0;
	// Of the area round the spur where no other car may stop.
	constexpr double HalfWidth = 500.0;

	/** @return Where the buffer stop stands. */
	FVector2D GetInnerEnd(const FShieldRailRegion& Region);
	/** @return Where the ammunition car stands at the gun. */
	FVector2D GetCarPlace(const FShieldRailRegion& Region);
	/** @return The spur and the way to it, for other cars to keep out of. */
	FShieldRailObstacle GetKeptFree(const FShieldRailRegion& Region);
	/** @return The track that ends at the buffer stop; null while there is none. */
	const FShieldRailTrack* Find(const FShieldRailNetwork& Network, const FShieldRailRegion& Region);
	/** @return Where the buffer stop of the second dead end stands. */
	FVector2D GetSecondInnerEnd(const FShieldRailRegion& Region);
	/** @return The track of the second dead end; null while there is none. */
	const FShieldRailTrack* FindSecond(const FShieldRailNetwork& Network, const FShieldRailRegion& Region);
	/** @return Every dead end of the region, for other cars to keep out of. */
	TArray<FShieldRailObstacle> GetAllKeptFree(const FShieldRailRegion& Region);
	/** @return Whether a car can drive from the hall of the HQ into every dead end of the region. */
	bool GetCanBeReached(const FShieldRailNetwork& Network, const FShieldRailRegion& Region);
	/** Takes away spurs that hang on nothing or belong to no region of these any more. */
	void RemoveLoose(const TArray<FShieldRailRegion>& Regions, FShieldRailNetwork& InOutNetwork);
	/** Lays the spurs of a region beside the loop that it does not have yet. */
	void LayToLoop(const FShieldRailRegion& Region, const FShieldRailTerrain& Terrain, FShieldRailNetwork& InOutNetwork);
}
