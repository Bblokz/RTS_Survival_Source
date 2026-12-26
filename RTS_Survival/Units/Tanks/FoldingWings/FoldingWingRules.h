// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Player/Abilities.h"

/** @brief Decisions of a row of folding parts that need no world, so tests can run them. */
namespace FoldingWingRules
{
	/** @return Whether an order of this kind drives the vehicle, so its parts have to be in first. */
	inline bool GetIsDriveOrder(const EAbilityID ActiveOrder)
	{
		return ActiveOrder == EAbilityID::IdMove || ActiveOrder == EAbilityID::IdPatrol
			|| ActiveOrder == EAbilityID::IdReverseMove;
	}

	/**
	 * @brief Decides whether parts that come in before the vehicle drives may be out now.
	 * @param SecondsStill How long the vehicle has stood still.
	 * @param SecondsNeeded How long it must have stood still.
	 * @param bWaitsForFoldIn Whether an order or a turn waits for the parts to come in.
	 * @param ActiveOrder Order the vehicle carries out now.
	 */
	inline bool GetMayBeOpen(const float SecondsStill, const float SecondsNeeded, const bool bWaitsForFoldIn,
	                         const EAbilityID ActiveOrder)
	{
		return SecondsStill > 0.f && SecondsStill >= SecondsNeeded && not bWaitsForFoldIn
			&& not GetIsDriveOrder(ActiveOrder);
	}
}
