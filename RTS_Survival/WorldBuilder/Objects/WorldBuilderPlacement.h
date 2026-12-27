// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UWorldBuilderTerrain;
struct FWorldBuilderCatalogEntry;
struct FWorldBuilderObject;

/** Where a saved object stands. The builder and the match both use this, so a map plays as it was built. */
namespace WorldBuilderPlacement
{
	FTransform GetObjectTransform(const UWorldBuilderTerrain& Terrain, const FWorldBuilderCatalogEntry& Entry,
	                              const FWorldBuilderObject& Object);
	/** @return How far from its middle the ground still changes how the object stands; 0 when only the ground under the middle does. */
	double GetSlopeReachCm(const FWorldBuilderCatalogEntry& Entry, const FWorldBuilderObject& Object);
}
