// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Removes the units a world division lost on a mission map from its roster (see Docs/Missions/DivisionEntry.md). */
namespace WorldDivisionMissionLosses
{
	/**
	 * @brief Removes one roster entry per lost unit, matched by subtype and taken from the back like world damage.
	 * A loss with no matching entry left (the roster changed since the launch) is skipped.
	 * @param Roster The division's subtype entries; duplicates are several units of that type.
	 * @param LostEntries One entry per unit lost on the mission map.
	 * @return How many entries were removed.
	 */
	template <typename SubtypeType>
	int32 RemoveLostEntries(TArray<SubtypeType>& Roster, const TArray<SubtypeType>& LostEntries)
	{
		int32 RemovedCount = 0;
		for (const SubtypeType& LostEntry : LostEntries)
		{
			const int32 RosterIndex = Roster.FindLast(LostEntry);
			if (RosterIndex == INDEX_NONE)
			{
				continue;
			}

			Roster.RemoveAt(RosterIndex);
			RemovedCount++;
		}

		return RemovedCount;
	}
}
