// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpWeaponRangeHelpers.h"

/**
 * @brief The weapon range ring around something the player is still placing. It has the look of the ring around a
 * hovered unit, follows the placed actor and its yaw, and comes from the radius pool.
 * The owner has to call Hide on every way its placement ends.
 */
struct FPlacementRangeRing
{
	/**
	 * @brief Replaces the ring shown so far by one around this actor.
	 * @param PlacementActor The preview the ring follows; its +X is the front of a gun with a yaw limit.
	 * @param WeaponRange What to show; nothing is shown without a weapon.
	 */
	void Show(AActor& PlacementActor, const FLongestWeaponRange& WeaponRange);

	/** @brief Gives the ring back to the pool; does nothing when none is shown. */
	void Hide(const UObject& WorldContextObject);

	/** @return Whether the pool still draws the ring; the pool may hand the oldest ring to a new one. */
	bool GetIsShown(const UObject& WorldContextObject) const;

	/** @return The range and yaw limit last shown; without a weapon after Hide. */
	const FLongestWeaponRange& GetWeaponRange() const { return M_WeaponRange; }

private:
	int32 M_RadiusId = INDEX_NONE;
	FLongestWeaponRange M_WeaponRange;
};
