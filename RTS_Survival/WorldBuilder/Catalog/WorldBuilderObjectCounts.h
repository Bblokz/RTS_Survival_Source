// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderObject;

/** How many things stand on a map. Decals and doodads have a limit of their own; everything else is an object. */
struct FWorldBuilderObjectCounts
{
	int32 Objects = 0;
	int32 Doodads = 0;

	/** @param Change 1 for one more, -1 for one less. */
	void Add(FName CatalogId, int32 Change = 1);
	/** @return How many more things of the same sort fit on the map. */
	int32 GetRoomFor(FName CatalogId) const;
	/** @return Whether the map can hold all of them. */
	bool GetFits() const;

	bool operator==(const FWorldBuilderObjectCounts& Other) const = default;
};

namespace WorldBuilderObjectCounts
{
	/** @return Whether the catalog has it under Decals, doodads. */
	bool GetIsDoodad(FName CatalogId);
	FWorldBuilderObjectCounts Count(const TArray<FWorldBuilderObject>& Objects);
}
