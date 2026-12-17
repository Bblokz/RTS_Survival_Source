// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

/**
 * @brief Whether gameplay asks the host's visibility grid (URTSHostVisibilitySubsystem) who sees a unit, and which
 * player slots a person drives. Off in every game with one human player: there the fog on screen keeps deciding
 * and each reader pays one test of a flag.
 * URTSHostVisibilitySubsystem turns it on while a person drives a slot other than player 1 and off again when that
 * player leaves or the world ends. The flag is one for the process: it is on while at least one world reads its
 * grid, so a reader that finds it on asks for its own world next (GetIsEnabledInWorldOf, GetIsHumanViewerInWorldOf).
 * Game thread only.
 */
class FRTSHostVisibilityReads
{
public:
	/**
	 * @return Whether target visibility and body contact ask the grid instead of the fog on screen in at least one
	 * world of this process.
	 */
	static FORCEINLINE bool GetIsEnabled()
	{
		return bM_IsEnabled;
	}

	/**
	 * @return Bits (FRTSPlayers::GetPlayerBit) of the slots a person drives; player 1 only while not enabled. With
	 * several worlds reading their grid this is the mask of the one that turned its reads on last: gameplay asks
	 * for its own world instead (GetIsHumanViewerInWorldOf).
	 */
	static FORCEINLINE uint8 GetHumanPlayersMask()
	{
		return M_HumanPlayersMask;
	}

	/** @return Whether a person drives this slot, going by GetHumanPlayersMask. Unset and neutral owners never match. */
	static FORCEINLINE bool GetIsHumanViewer(const int32 Player)
	{
		return FRTSPlayers::IsPlayerInMask(Player, M_HumanPlayersMask);
	}

	/**
	 * @brief The second test of a reader that found GetIsEnabled on: another world of the process may be the one
	 * that reads its grid.
	 * @return Whether gameplay in the world of this object reads that world's grid.
	 */
	static bool GetIsEnabledInWorldOf(const UObject& WorldContextObject);

	/**
	 * @return Whether the world of this object reads its grid and a person drives this slot there. Unset and
	 * neutral owners never match.
	 */
	static bool GetIsHumanViewerInWorldOf(const UObject& WorldContextObject, int32 Player);

	/**
	 * @return Whether something other than the fog hides the actor (still spawning, parked, garrisoned, packed up).
	 * False for an actor that is shown and for one only the fog of player 1 hides.
	 */
	static bool GetIsHiddenForNonFogReason(const AActor& Actor);

	/**
	 * @brief Whether a body is out of reach of blasts and hulls because it is hidden.
	 * @return With one human player: whether the actor is hidden, the fog of player 1 included. While the actor's
	 * world reads its grid the fog of player 1 is one player's picture and takes nobody out of the world: only
	 * GetIsHiddenForNonFogReason.
	 */
	static FORCEINLINE bool GetIsHiddenFromBodyContact(const AActor& Actor)
	{
		if (UNLIKELY(bM_IsEnabled))
		{
			if (GetIsEnabledInWorldOf(Actor))
			{
				return GetIsHiddenForNonFogReason(Actor);
			}
		}
		return Actor.IsHidden();
	}

private:
	friend class URTSHostVisibilitySubsystem;

	static bool bM_IsEnabled;
	static uint8 M_HumanPlayersMask;
};
