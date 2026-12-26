// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderPathing.h"

class UWorldBuilderCatalog;
class UWorldBuilderTerrain;
struct FWorldBuilderDocument;

/** A problem that the map check found. */
struct FWorldBuilderIssue
{
	// Something on the map does not work; the others are advice.
	bool bIsError = false;
	FText Text;
	// Where to look; unset for problems of the whole map.
	TOptional<FVector2D> Place;
	// A match cannot begin: there are too few start positions, or something stands on one.
	bool bIsCritical = false;
};

/** What the map check found at its worst, for the sign on its button. */
enum class EWorldBuilderCheckResult : uint8
{
	Fine,
	// The match works, but something on the map does not or could be better.
	Problems,
	// The match cannot begin.
	Critical
};

/** Checks whether a match on the map would work, before the player finds out in one. */
namespace WorldBuilderValidation
{
	/**
	 * @param Document Map to check.
	 * @param Terrain Its ground as shown in the builder.
	 * @param Catalog Used to tell resources and blocking objects from scenery.
	 * @param GetFoot Of an object of the catalog.
	 * @return The problems, critical ones first, then errors; empty when the map is ready.
	 */
	TArray<FWorldBuilderIssue> Check(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                                 const UWorldBuilderCatalog& Catalog, TFunctionRef<FWorldBuilderFoot(FName)> GetFoot);
	/** @return Whether a match can begin; errors that are not critical do not stop it. */
	bool GetCanPlay(const TArray<FWorldBuilderIssue>& Issues);
	EWorldBuilderCheckResult GetResult(const TArray<FWorldBuilderIssue>& Issues);
	/** @return Whether any two starts of a skirmish map have the crystals that two people on two PCs arrive for. */
	bool GetIsFitForLan(const FWorldBuilderDocument& Document);
}
