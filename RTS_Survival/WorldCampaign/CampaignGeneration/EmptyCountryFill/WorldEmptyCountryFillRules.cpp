// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldEmptyCountryFillRules.h"

#include "Math/RandomStream.h"

namespace WorldEmptyCountryFillConstants
{
	// Keeps the roulette and anchor streams apart from every other stream made from the campaign seed.
	constexpr int32 RouletteSeedSalt = 0x5EED0C17;
	constexpr int32 AnchorSeedSalt = 0x0A9C4021;
	constexpr int32 CountryOrderSeedStep = 7919;
}

bool WorldEmptyCountryFillRules::GetIsDealableItem(const EMapEnemyItem EnemyItem)
{
	return EnemyItem != EMapEnemyItem::None && EnemyItem != EMapEnemyItem::EnemyHQ
		&& EnemyItem != EMapEnemyItem::EnemyWall;
}

void WorldEmptyCountryFillRules::BuildShuffledRoulette(const TArray<EMapEnemyItem>& ConfiguredItems, const int32 Seed,
                                                       TArray<EMapEnemyItem>& OutRoulette)
{
	OutRoulette.Reset();
	for (const EMapEnemyItem ConfiguredItem : ConfiguredItems)
	{
		if (GetIsDealableItem(ConfiguredItem))
		{
			OutRoulette.Add(ConfiguredItem);
		}
	}

	// Fisher-Yates with the seeded stream, so the order depends on the seed alone.
	const FRandomStream ShuffleStream(Seed ^ WorldEmptyCountryFillConstants::RouletteSeedSalt);
	for (int32 LastIndex = OutRoulette.Num() - 1; LastIndex > 0; --LastIndex)
	{
		OutRoulette.Swap(LastIndex, ShuffleStream.RandRange(0, LastIndex));
	}
}

EMapEnemyItem WorldEmptyCountryFillRules::GetItemForEmptyCountry(const TArray<EMapEnemyItem>& Roulette,
                                                                 const int32 EmptyCountryOrder)
{
	if (Roulette.Num() == 0 || EmptyCountryOrder < 0)
	{
		return EMapEnemyItem::None;
	}

	return Roulette[EmptyCountryOrder % Roulette.Num()];
}

int32 WorldEmptyCountryFillRules::PickFreeAnchorIndex(const int32 FreeAnchorCount, const int32 Seed,
                                                      const int32 EmptyCountryOrder)
{
	if (FreeAnchorCount <= 0)
	{
		return INDEX_NONE;
	}

	using namespace WorldEmptyCountryFillConstants;
	const FRandomStream AnchorStream((Seed ^ AnchorSeedSalt) + EmptyCountryOrder * CountryOrderSeedStep);
	return AnchorStream.RandRange(0, FreeAnchorCount - 1);
}
