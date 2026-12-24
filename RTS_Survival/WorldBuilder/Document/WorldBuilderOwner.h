// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

enum class EWorldBuilderMapType : uint8;

/**
 * Whom a placed building or unit belongs to. A player owns what the one who starts at that start position gets. Written
 * into saved maps: never change a value.
 */
enum class EWorldBuilderOwner : uint8
{
	// Trees, rocks, houses and everything else that nobody owns.
	None = 0,
	Player1 = 1,
	Player2 = 2,
	Player3 = 3,
	Player4 = 4,
	// The enemy of a mission or co-op map, with or without a base.
	Enemy = 5,
	// Keep last: the number of owners.
	Count
};

/** Which owners a map knows and what they are called there. */
namespace WorldBuilderOwners
{
	/** @return The owners that units can have on this kind of map; never None. */
	TConstArrayView<EWorldBuilderOwner> Get(EWorldBuilderMapType Type);
	/** @return The owner itself, or the one that takes its place on this kind of map. */
	EWorldBuilderOwner Fit(EWorldBuilderOwner Owner, EWorldBuilderMapType Type);
	/** @return Index of the start position where the owner begins, or INDEX_NONE for the enemy and None. */
	int32 GetStart(EWorldBuilderOwner Owner);
	bool GetIsPlayer(EWorldBuilderOwner Owner);
	/** @return For the player, such as "Second player". */
	FText GetName(EWorldBuilderOwner Owner, EWorldBuilderMapType Type);
	/** @return Who begins at a start position, such as "Enemy base"; on a skirmish map "Start 2". */
	FText GetStartName(int32 Start, EWorldBuilderMapType Type);
	/** @return Whose units stand at a start position. */
	EWorldBuilderOwner GetStartOwner(int32 Start, EWorldBuilderMapType Type);
	FLinearColor GetColor(EWorldBuilderOwner Owner);
}
