// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UWorldBuilderCatalog;
class UWorldBuilderTerrain;
struct FWorldBuilderDocument;
struct FWorldBuilderIssue;
struct FWorldBuilderObject;
struct FWorldBuilderObjective;
struct FWorldBuilderPoint;

/** The part of the map check about buildings and units that belong to somebody. */
namespace WorldBuilderOwnedObjectCheck
{
	/**
	 * @brief Finds placed units and buildings that would not come into a match, or would stand in the way there.
	 * @param Terrain The ground as shown in the builder.
	 * @param Issues Receives one line for each kind of problem and owner, not one for each unit.
	 */
	void Check(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain, const UWorldBuilderCatalog& Catalog,
	           TArray<FWorldBuilderIssue>& Issues);

	/** @return A target of the objective that belongs to the wrong side; null when there is none. */
	const FWorldBuilderObject* FindWrongTarget(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                                  const FWorldBuilderObjective& Objective);
	/** @return Whether a placed unit or a force of one of these owners stands in the region from the start. */
	bool GetHasUnitIn(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderPoint& Region,
	                  TConstArrayView<EWorldBuilderOwner> Owners);
}
