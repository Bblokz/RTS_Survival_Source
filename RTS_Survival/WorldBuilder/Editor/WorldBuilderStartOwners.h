// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderDocument;
struct FWorldBuilderEdit;

/**
 * Changes of the start positions that also concern the placed units: on a skirmish map the number of a start is the number
 * of its player, so units have to follow when a start gets another number. The edit receives both changes for undo.
 */
namespace WorldBuilderStartOwners
{
	/** Removes a start. Its units wait for a start with the last number, where the map check reports them. */
	void RemoveStart(FWorldBuilderDocument& Document, int32 Start, FWorldBuilderEdit& OutEdit);

	/** Two players change places. Their units and forces stay at the base where they stand; those of the enemy stay the enemy's. */
	void SwapStarts(FWorldBuilderDocument& Document, int32 First, int32 Second, FWorldBuilderEdit& OutEdit);
}
