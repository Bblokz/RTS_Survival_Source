// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldCampaign/CampaignGeneration/Enums/Enum_MapEnemyItem.h"

/**
 * @brief Pure rules for giving every country without a target one enemy item after generation, so the player has
 * something to liberate there and the country's build spots do not start open. Covered by automation tests
 * (RTS.WorldCampaign.EmptyCountryFill).
 */
namespace WorldEmptyCountryFillRules
{
	/** @return true for an item the roulette may deal; the enemy HQ, the wall and None are never dealt. */
	RTS_SURVIVAL_API bool GetIsDealableItem(EMapEnemyItem EnemyItem);

	/**
	 * @brief Makes the roulette of one campaign: the configured items without the ones that may not be dealt,
	 * shuffled by the campaign seed. The same seed always gives the same order.
	 * @param ConfiguredItems The roulette of the difficulty, as authored.
	 * @param Seed The campaign generation seed.
	 * @param OutRoulette Receives the shuffled roulette; empty when nothing can be dealt.
	 */
	RTS_SURVIVAL_API void BuildShuffledRoulette(const TArray<EMapEnemyItem>& ConfiguredItems, int32 Seed,
	                                            TArray<EMapEnemyItem>& OutRoulette);

	/**
	 * @brief The item for the nth empty country; the roulette starts again after its last item.
	 * @param Roulette The shuffled roulette.
	 * @param EmptyCountryOrder 0 for the first empty country, 1 for the second, and so on.
	 * @return The item, or None for an empty roulette or a negative order.
	 */
	RTS_SURVIVAL_API EMapEnemyItem GetItemForEmptyCountry(const TArray<EMapEnemyItem>& Roulette,
	                                                      int32 EmptyCountryOrder);

	/**
	 * @brief Picks which of a country's free anchors gets the item, by the campaign seed and the country's order.
	 * @param FreeAnchorCount Number of free anchors in the country.
	 * @param Seed The campaign generation seed.
	 * @param EmptyCountryOrder 0 for the first empty country, 1 for the second, and so on.
	 * @return Index into the free anchors, or INDEX_NONE when the country has none.
	 */
	RTS_SURVIVAL_API int32 PickFreeAnchorIndex(int32 FreeAnchorCount, int32 Seed, int32 EmptyCountryOrder);
}
