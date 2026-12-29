// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** What the mission has to do while the player has no headquarters. */
enum class EVelbertHeadquartersNeed : uint8
{
	None,
	Spare,
	Lost
};

/**
 * @brief Decides when a missing headquarters is late, missing for good, or lost. The profile delivers it in the
 * background, in 3 to 9 seconds on a quiet machine and later on a slow one; a spare one that comes too early makes two.
 */
struct FVelbertHeadquartersRule
{
	// A unit can be gone for a moment without being dead.
	static constexpr float SettleSeconds = 1.f;
	// Without a profile nothing ever reports that it is done.
	static constexpr float LongestWaitSeconds = 30.f;

	/**
	 * @param bHasHadOne Whether the player ever had one in this mission.
	 * @param bIsProfileDone Whether the profile has delivered everything it has.
	 * @param SecondsWithout How long there has been none.
	 */
	static EVelbertHeadquartersNeed GetNeed(const bool bHasHadOne, const bool bIsProfileDone, const float SecondsWithout)
	{
		if (SecondsWithout < SettleSeconds)
		{
			return EVelbertHeadquartersNeed::None;
		}
		if (bHasHadOne)
		{
			return EVelbertHeadquartersNeed::Lost;
		}
		const bool bIsOver = bIsProfileDone || SecondsWithout >= LongestWaitSeconds;
		return bIsOver ? EVelbertHeadquartersNeed::Spare : EVelbertHeadquartersNeed::None;
	}

	/** @return The room the headquarters that stays needs in addition, to hold what fitted in the other one. */
	static int32 GetMissingRoom(const int32 OtherRoom, const int32 OwnRoom)
	{
		return FMath::Max(0, OtherRoom - OwnRoom);
	}
};
