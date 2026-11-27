// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldEmptyCountryFillSettings.h"

UWorldEmptyCountryFillSettings::UWorldEmptyCountryFillSettings()
{
	bFillEmptyCountries = true;
	bMakeAnchorForCountryWithoutAnchors = true;
	const auto AddRoulette = [this](const ERTSGameDifficulty Difficulty, const TArray<EMapEnemyItem>& Items)
	{
		FWorldEnemyItemRoulette Roulette;
		Roulette.Items = Items;
		RouletteByDifficulty.Add(Difficulty, Roulette);
	};
	// Harder difficulties deal fewer barracks and more of the items that are harder to take.
	AddRoulette(ERTSGameDifficulty::NewToRTS, {
		            EMapEnemyItem::Barracks, EMapEnemyItem::Barracks, EMapEnemyItem::SupplyDepo, EMapEnemyItem::Barracks
	            });
	AddRoulette(ERTSGameDifficulty::Normal, {
		            EMapEnemyItem::Barracks, EMapEnemyItem::Factory, EMapEnemyItem::Barracks, EMapEnemyItem::SupplyDepo
	            });
	AddRoulette(ERTSGameDifficulty::Hard, {
		            EMapEnemyItem::Barracks, EMapEnemyItem::Factory, EMapEnemyItem::Airfield, EMapEnemyItem::Barracks,
		            EMapEnemyItem::FortifiedCheckpoint
	            });
	AddRoulette(ERTSGameDifficulty::Brutal, {
		            EMapEnemyItem::Factory, EMapEnemyItem::Barracks, EMapEnemyItem::Airfield,
		            EMapEnemyItem::FortifiedCheckpoint, EMapEnemyItem::Factory
	            });
	AddRoulette(ERTSGameDifficulty::Ironman, {
		            EMapEnemyItem::Factory, EMapEnemyItem::Airfield, EMapEnemyItem::FortifiedCheckpoint,
		            EMapEnemyItem::ResearchFacility, EMapEnemyItem::Factory
	            });
}

const TArray<EMapEnemyItem>& UWorldEmptyCountryFillSettings::GetRouletteItems(const ERTSGameDifficulty Difficulty) const
{
	const FWorldEnemyItemRoulette* const Roulette = RouletteByDifficulty.Find(Difficulty);
	if (Roulette != nullptr && Roulette->Items.Num() > 0)
	{
		return Roulette->Items;
	}

	static const TArray<EMapEnemyItem> NoItems;
	const FWorldEnemyItemRoulette* const NormalRoulette = RouletteByDifficulty.Find(ERTSGameDifficulty::Normal);
	return NormalRoulette != nullptr ? NormalRoulette->Items : NoItems;
}
