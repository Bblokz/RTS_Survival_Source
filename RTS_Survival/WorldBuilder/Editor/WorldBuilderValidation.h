// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UWorldBuilderCatalog;
class UWorldBuilderTerrain;
struct FWorldBuilderDocument;

/** A problem that the map check found. */
struct FWorldBuilderIssue
{
	// Errors stop a match on the map; the others are advice.
	bool bIsError = false;
	FText Text;
	// Where to look; unset for problems of the whole map.
	TOptional<FVector2D> Place;
};

/** Checks whether a match on the map would work, before the player finds out in one. */
namespace WorldBuilderValidation
{
	/**
	 * @param Document Map to check.
	 * @param Terrain Its ground as shown in the builder.
	 * @param Catalog Used to tell resources and blocking objects from scenery.
	 * @param GetRadiusCm Size of a catalog object at scale 1.
	 * @return The problems, errors first; empty when the map is ready.
	 */
	TArray<FWorldBuilderIssue> Check(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                                 const UWorldBuilderCatalog& Catalog, TFunctionRef<float(FName)> GetRadiusCm);
	bool GetCanPlay(const TArray<FWorldBuilderIssue>& Issues);
	/** @return Whether any two starts of a skirmish map have the crystals that two people on two PCs arrive for. */
	bool GetIsFitForLan(const FWorldBuilderDocument& Document);
}
