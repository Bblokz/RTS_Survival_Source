// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "RTS_Survival/WorldCampaign/CampaignGeneration/EmptyCountryFill/WorldEmptyCountryFillRules.h"
#include "RTS_Survival/WorldCampaign/CampaignGeneration/EmptyCountryFill/WorldEmptyCountryFillSettings.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldEmptyCountryRouletteTest, "RTS.WorldCampaign.EmptyCountryFill.Roulette",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldEmptyCountryRouletteTest::RunTest(const FString& Parameters)
{
	const TArray<EMapEnemyItem> Configured = {
		EMapEnemyItem::Barracks, EMapEnemyItem::Factory, EMapEnemyItem::Barracks, EMapEnemyItem::Barracks,
		EMapEnemyItem::EnemyHQ, EMapEnemyItem::None, EMapEnemyItem::EnemyWall, EMapEnemyItem::Airfield,
		EMapEnemyItem::SupplyDepo, EMapEnemyItem::ResearchFacility
	};
	constexpr int32 DealableCount = 7;
	constexpr int32 FirstSeed = 1337;

	TArray<EMapEnemyItem> Roulette;
	WorldEmptyCountryFillRules::BuildShuffledRoulette(Configured, FirstSeed, Roulette);
	TestEqual(TEXT("The HQ, the wall and None are left out"), Roulette.Num(), DealableCount);
	TestFalse(TEXT("No HQ in the roulette"), Roulette.Contains(EMapEnemyItem::EnemyHQ));
	TestFalse(TEXT("No wall in the roulette"), Roulette.Contains(EMapEnemyItem::EnemyWall));
	int32 BarracksCount = 0;
	for (const EMapEnemyItem Item : Roulette)
	{
		BarracksCount += Item == EMapEnemyItem::Barracks ? 1 : 0;
	}
	TestEqual(TEXT("The shuffle keeps how often an item is in the roulette"), BarracksCount, 3);

	TArray<EMapEnemyItem> SameSeedRoulette;
	WorldEmptyCountryFillRules::BuildShuffledRoulette(Configured, FirstSeed, SameSeedRoulette);
	TestTrue(TEXT("The same seed gives the same order"), Roulette == SameSeedRoulette);

	// Not every seed has to differ from every other, but over a run of seeds the order must change.
	int32 DifferentOrders = 0;
	constexpr int32 SeedsToTry = 20;
	for (int32 SeedOffset = 1; SeedOffset <= SeedsToTry; ++SeedOffset)
	{
		TArray<EMapEnemyItem> OtherRoulette;
		WorldEmptyCountryFillRules::BuildShuffledRoulette(Configured, FirstSeed + SeedOffset, OtherRoulette);
		DifferentOrders += OtherRoulette == Roulette ? 0 : 1;
	}
	TestTrue(TEXT("Other seeds shuffle differently"), DifferentOrders > SeedsToTry / 2);

	TestEqual(TEXT("The first empty country gets the first item"),
	          WorldEmptyCountryFillRules::GetItemForEmptyCountry(Roulette, 0), Roulette[0]);
	TestEqual(TEXT("The roulette starts again after its last item"),
	          WorldEmptyCountryFillRules::GetItemForEmptyCountry(Roulette, DealableCount + 2), Roulette[2]);
	TestEqual(TEXT("An empty roulette deals nothing"),
	          WorldEmptyCountryFillRules::GetItemForEmptyCountry(TArray<EMapEnemyItem>(), 0), EMapEnemyItem::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldEmptyCountryAnchorPickTest, "RTS.WorldCampaign.EmptyCountryFill.AnchorPick",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldEmptyCountryAnchorPickTest::RunTest(const FString& Parameters)
{
	constexpr int32 Seed = 42;
	constexpr int32 FreeAnchorCount = 6;
	TestEqual(TEXT("A country without free anchors gets none"),
	          WorldEmptyCountryFillRules::PickFreeAnchorIndex(0, Seed, 0), static_cast<int32>(INDEX_NONE));
	for (int32 CountryOrder = 0; CountryOrder < 12; ++CountryOrder)
	{
		const int32 PickedIndex = WorldEmptyCountryFillRules::PickFreeAnchorIndex(FreeAnchorCount, Seed, CountryOrder);
		TestTrue(TEXT("The pick is one of the free anchors"), PickedIndex >= 0 && PickedIndex < FreeAnchorCount);
		TestEqual(TEXT("The same seed and country pick the same anchor"), PickedIndex,
		          WorldEmptyCountryFillRules::PickFreeAnchorIndex(FreeAnchorCount, Seed, CountryOrder));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldEmptyCountrySettingsTest, "RTS.WorldCampaign.EmptyCountryFill.Settings",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldEmptyCountrySettingsTest::RunTest(const FString& Parameters)
{
	const UWorldEmptyCountryFillSettings* const Settings = UWorldEmptyCountryFillSettings::Get();
	const ERTSGameDifficulty Difficulties[] = {
		ERTSGameDifficulty::NewToRTS, ERTSGameDifficulty::Normal, ERTSGameDifficulty::Hard, ERTSGameDifficulty::Brutal,
		ERTSGameDifficulty::Ironman
	};
	for (const ERTSGameDifficulty Difficulty : Difficulties)
	{
		TArray<EMapEnemyItem> Roulette;
		WorldEmptyCountryFillRules::BuildShuffledRoulette(Settings->GetRouletteItems(Difficulty), 1, Roulette);
		TestTrue(TEXT("Every difficulty has something to deal"), Roulette.Num() > 0);
	}
	TestTrue(TEXT("Easy and hard deal from different roulettes"),
	         Settings->GetRouletteItems(ERTSGameDifficulty::NewToRTS) != Settings->GetRouletteItems(
		         ERTSGameDifficulty::Ironman));
	return true;
}

#endif
