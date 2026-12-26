// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTypes.h"

/** @brief What to look for on the map before track is planned. */
struct FShieldRailObstacleQuery
{
	// The ground plan that is searched; make it with GetAreaAround.
	FBox2D Area = FBox2D(ForceInit);
	// The height around which things stand.
	double Height = 0.0;
	// What stands on these platforms is not in the way: the platforms count as a whole already.
	TArray<FShieldRailRegion> Regions;
	// The building that is held for placement, for example.
	TArray<const AActor*> IgnoredActors;
};

/** Finds the rocks, walls, wrecks and buildings that track has to go round. */
namespace ShieldRailObstacles
{
	/** @return An area with room for every detour round a base and the points that a player dragged over. */
	FBox2D GetAreaAround(const TArray<FShieldRailRegion>& Regions, const TArray<FVector2D>& Points);

	/**
	 * @brief Adds everything that stands in an area to the terrain. Collect once when a preview starts, not for every move
	 * of the mouse.
	 * @param World The world to look in.
	 * @param Query Where to look and what to leave out.
	 * @param InOutTerrain Its ground height has to be set already; low things and things high above it do not count.
	 * @return How many obstacles were added. They are sorted, so the same map always gives the same track.
	 */
	int32 AddFromWorld(const UWorld& World, const FShieldRailObstacleQuery& Query, FShieldRailTerrain& InOutTerrain);

	/** @return For the log: the actors at a point that count for placement. */
	FString GetNameAt(const UWorld& World, const FVector2D& Point);
}
