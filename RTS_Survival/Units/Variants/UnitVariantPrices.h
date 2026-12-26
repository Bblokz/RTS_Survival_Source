// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

struct FTrainingOption;

/** @brief The price of the unit version a player has equipped; every place that prices a unit goes through here. */
namespace UnitVariantPrices
{
	/**
	 * @brief Turns the base unit's price into the price of the version this player trains.
	 * @param WorldContextObject Any object in the match.
	 * @param Owner Whose choice counts; an enemy keeps the base price.
	 * @param Option The unit; types without versions keep the base price.
	 * @param InOutCosts The price of the base unit.
	 */
	void ApplyEquipped(const UObject* WorldContextObject, const int32 Owner, const FTrainingOption& Option,
	                   TMap<ERTSResourceType, int32>& InOutCosts);
}
