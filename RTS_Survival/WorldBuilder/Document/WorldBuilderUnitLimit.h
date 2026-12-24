// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderMission.h"

/** How many units a side can have before the map stops bringing in more. */
namespace WorldBuilderUnitLimit
{
	// Squads and vehicles. A squad counts once, however many soldiers it has.
	inline constexpr int32 MaxUnits = 300;

	/**
	 * @param Rules Those of the map; the maker can turn the limit off.
	 * @param Living Squads and vehicles of the side.
	 * @param Coming Those that are on their way.
	 * @return How many more the map may bring in; 0 when the side is full.
	 */
	inline int32 GetRoom(const FWorldBuilderMatchRules& Rules, const int32 Living, const int32 Coming)
	{
		return Rules.bHasUnitLimit ? FMath::Max(MaxUnits - Living - Coming, 0) : MAX_int32;
	}
}
