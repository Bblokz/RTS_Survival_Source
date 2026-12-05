// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "RTS_Survival/WorldCampaign/CampaignProgress/WorldCampaignRulesSettings.h"
#include "RTS_Survival/WorldCampaign/EnemyTurn/WorldEnemyPersonality.h"
#include "RTS_Survival/WorldCampaign/EnemyTurn/WorldEnemyPersonalitySettings.h"

namespace WorldEnemyPersonalityTestData
{
	constexpr int32 ConvoyCost = 2;
	constexpr int32 DivisionCost = 4;

	TArray<FWorldEnemyTurnPlace> MakeCandidates()
	{
		TArray<FWorldEnemyTurnPlace> Candidates;
		const FVector2D Locations[] = {
			FVector2D(0.f, 0.f), FVector2D(1000.f, 0.f), FVector2D(5000.f, 0.f), FVector2D(9000.f, 0.f)
		};
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Locations); ++Index)
		{
			FWorldEnemyTurnPlace Place;
			Place.Key = FGuid(Index + 1, 0, 0, 0);
			Place.Location = Locations[Index];
			Candidates.Add(Place);
		}
		return Candidates;
	}

	FWorldEnemyTargetContext MakeContext()
	{
		FWorldEnemyTargetContext Context;
		Context.StruckLocations = {FVector2D(900.f, 0.f)};
		Context.bHasPlayerHQ = true;
		Context.PlayerHQLocation = FVector2D(0.f, 0.f);
		Context.bHasEnemyHQ = true;
		Context.EnemyHQLocation = FVector2D(10000.f, 0.f);
		Context.bHasChainHead = true;
		Context.ChainHeadLocation = FVector2D(5200.f, 0.f);
		return Context;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldEnemyPersonalityStandardTest, "RTS.WorldCampaign.EnemyPersonality.StandardIsPlain",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldEnemyPersonalityStandardTest::RunTest(const FString& Parameters)
{
	using namespace WorldEnemyPersonalityTestData;
	const FWorldEnemyPersonality Standard;
	FWorldCampaignRuleNumbers Numbers;
	Numbers.EnemyBudgetPerTurn = 10;
	for (const float Alert : {0.f, 0.15f, 0.5f, 1.f})
	{
		const FWorldEnemyBudgetSplit Plain = WorldCampaignRules::SplitEnemyBudget(Numbers, Alert);
		const FWorldEnemyBudgetSplit Split = WorldEnemyPersonalityRules::SplitBudget(Numbers, Alert, Standard);
		TestEqual(TEXT("Standard splits the budget as the plain rule"), Split.ReactionPoints, Plain.ReactionPoints);
		TestEqual(TEXT("And the freeze gets the rest"), Split.FreezePoints, Plain.FreezePoints);
	}

	for (int32 Points = 0; Points <= 20; ++Points)
	{
		const FWorldEnemyReactionPurchase Plain = WorldEnemyTurnPlanning::PlanReactionPurchase(
			Points, ConvoyCost, DivisionCost, Standard.MaxPiecesPerTurn);
		const FWorldEnemyReactionPurchase Purchase = WorldEnemyPersonalityRules::PlanPurchase(
			Points, ConvoyCost, DivisionCost, Standard);
		TestEqual(TEXT("Standard buys the plain divisions"), Purchase.DivisionCount, Plain.DivisionCount);
		TestEqual(TEXT("Standard buys the plain convoys"), Purchase.ConvoyCount, Plain.ConvoyCount);
		TestEqual(TEXT("Standard keeps the plain rest"), Purchase.PointsLeft, Plain.PointsLeft);
	}

	const TArray<FWorldEnemyTurnPlace> Candidates = MakeCandidates();
	const FWorldEnemyTargetContext Context = MakeContext();
	const TArray<int32> Plain = WorldEnemyTurnPlanning::SelectReactionTargetIndices(
		Context.StruckLocations, Candidates, Standard.MaxTargetsPerTurn);
	TestTrue(TEXT("Standard picks the targets nearest the strike, as the plain rule"),
	         WorldEnemyPersonalityRules::SelectTargetIndices(Context, Candidates, Standard) == Plain);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldEnemyPersonalityBendsTest, "RTS.WorldCampaign.EnemyPersonality.BendsChoices",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldEnemyPersonalityBendsTest::RunTest(const FString& Parameters)
{
	using namespace WorldEnemyPersonalityTestData;
	FWorldCampaignRuleNumbers Numbers;
	Numbers.EnemyBudgetPerTurn = 10;

	FWorldEnemyPersonality Initiative;
	Initiative.MinReactionShare = 0.3f;
	TestEqual(TEXT("Initiative reacts without alert"),
	          WorldEnemyPersonalityRules::SplitBudget(Numbers, 0.f, Initiative).ReactionPoints, 3);
	FWorldEnemyPersonality FreezeFirst;
	FreezeFirst.MaxReactionShare = 0.5f;
	TestEqual(TEXT("A capped share keeps half for the freeze at full alert"),
	          WorldEnemyPersonalityRules::SplitBudget(Numbers, 1.f, FreezeFirst).FreezePoints, 5);

	FWorldEnemyPersonality Saver;
	Saver.SaveUpUntilPoints = 8;
	TestEqual(TEXT("A saver buys nothing below its wave size"),
	          WorldEnemyPersonalityRules::PlanPurchase(7, ConvoyCost, DivisionCost, Saver).GetPieceCount(), 0);
	TestEqual(TEXT("And keeps the points"),
	          WorldEnemyPersonalityRules::PlanPurchase(7, ConvoyCost, DivisionCost, Saver).PointsLeft, 7);
	TestEqual(TEXT("At the wave size it spends"),
	          WorldEnemyPersonalityRules::PlanPurchase(8, ConvoyCost, DivisionCost, Saver).DivisionCount, 2);

	FWorldEnemyPersonality ConvoysOnly;
	ConvoysOnly.DivisionShare = 0.f;
	ConvoysOnly.MaxPiecesPerTurn = 4;
	const FWorldEnemyReactionPurchase ConvoyPurchase = WorldEnemyPersonalityRules::PlanPurchase(
		20, ConvoyCost, DivisionCost, ConvoysOnly);
	TestEqual(TEXT("No division share buys no division"), ConvoyPurchase.DivisionCount, 0);
	TestEqual(TEXT("And fills the turn with convoys"), ConvoyPurchase.ConvoyCount, 4);
	TestEqual(TEXT("Spent and left add up"), ConvoyPurchase.PointsSpent + ConvoyPurchase.PointsLeft, 20);

	const TArray<FWorldEnemyTurnPlace> Candidates = MakeCandidates();
	const FWorldEnemyTargetContext Context = MakeContext();
	FWorldEnemyPersonality DigsIn;
	DigsIn.TargetWeightNearStrike = 0.f;
	DigsIn.TargetWeightNearEnemyHQ = 1.f;
	DigsIn.MaxTargetsPerTurn = 1;
	TestEqual(TEXT("A commander that digs in picks the target at its HQ"),
	          WorldEnemyPersonalityRules::SelectTargetIndices(Context, Candidates, DigsIn)[0], 3);
	FWorldEnemyPersonality GuardsChain = DigsIn;
	GuardsChain.TargetWeightNearEnemyHQ = 0.f;
	GuardsChain.TargetWeightNearChainHead = 1.f;
	TestEqual(TEXT("A chain guard picks the target at the newest relay"),
	          WorldEnemyPersonalityRules::SelectTargetIndices(Context, Candidates, GuardsChain)[0], 2);

	FWorldEnemyPersonality LightOnly;
	LightOnly.DivisionTypeWeights.Add(EWorldFieldDivisions::SovietLightArmorDivision, 1.f);
	FWorldEnemyReactionPurchase TwoDivisionsOneConvoy;
	TwoDivisionsOneConvoy.DivisionCount = 2;
	TwoDivisionsOneConvoy.ConvoyCount = 1;
	const TArray<EWorldFieldDivisions> Available = {
		EWorldFieldDivisions::SovietMediumArmorDivision, EWorldFieldDivisions::SovietLightArmorDivision
	};
	const TArray<EWorldFieldDivisions> LightTypes = WorldEnemyPersonalityRules::PlanPieceTypes(
		TwoDivisionsOneConvoy, Available, LightOnly, 77);
	TestEqual(TEXT("One entry per piece"), LightTypes.Num(), 3);
	TestTrue(TEXT("Only the weighted type is picked"),
	         LightTypes[0] == EWorldFieldDivisions::SovietLightArmorDivision
	         && LightTypes[1] == EWorldFieldDivisions::SovietLightArmorDivision);
	TestTrue(TEXT("Convoys come last"), LightTypes[2] == EWorldFieldDivisions::SovietSupplyConvoy);
	const TArray<EWorldFieldDivisions> OnlyMedium = {EWorldFieldDivisions::SovietMediumArmorDivision};
	TestTrue(TEXT("A weighted type that cannot be spawned falls back to what exists"),
	         WorldEnemyPersonalityRules::PlanPieceTypes(TwoDivisionsOneConvoy, OnlyMedium, LightOnly, 77)[0]
	         == EWorldFieldDivisions::SovietMediumArmorDivision);

	FWorldEnemyPersonality Besieger;
	Besieger.SiegeShare = 0.5f;
	TestEqual(TEXT("Half of four divisions besiege"), WorldEnemyPersonalityRules::GetSiegeDivisionCount(4, 2, Besieger), 2);
	TestEqual(TEXT("Nothing to besiege, no siege"), WorldEnemyPersonalityRules::GetSiegeDivisionCount(4, 0, Besieger), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldEnemyPersonalitySettingsTest, "RTS.WorldCampaign.EnemyPersonality.Settings",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldEnemyPersonalitySettingsTest::RunTest(const FString& Parameters)
{
	const UWorldEnemyPersonalitySettings* const Settings = UWorldEnemyPersonalitySettings::Get();
	TestTrue(TEXT("Several personalities to try"), Settings->Personalities.Num() >= 5);
	TSet<FName> Ids;
	for (const FWorldEnemyPersonality& Personality : Settings->Personalities)
	{
		TestFalse(TEXT("Every personality has an id"), Personality.PersonalityId.IsNone());
		Ids.Add(Personality.PersonalityId);
	}
	TestEqual(TEXT("Ids are unique"), Ids.Num(), Settings->Personalities.Num());
	TestTrue(TEXT("The default personality exists"), Settings->FindPersonality(Settings->DefaultPersonalityId) != nullptr);
	TestTrue(TEXT("An unknown saved id falls back to the default"),
	         Settings->GetPersonalityOrDefault(TEXT("NoSuchCommander")).PersonalityId == Settings->DefaultPersonalityId);

	constexpr int32 PersonalityCount = 6;
	TSet<int32> PickedIndices;
	for (int32 Seed = 0; Seed < 200; ++Seed)
	{
		const int32 PickedIndex = WorldEnemyPersonalityRules::SelectPersonalityIndexForSeed(Seed, PersonalityCount);
		TestTrue(TEXT("The seed picks one of the list"), PickedIndex >= 0 && PickedIndex < PersonalityCount);
		TestEqual(TEXT("The same seed picks the same personality"), PickedIndex,
		          WorldEnemyPersonalityRules::SelectPersonalityIndexForSeed(Seed, PersonalityCount));
		PickedIndices.Add(PickedIndex);
	}
	TestEqual(TEXT("Over many seeds every personality comes up"), PickedIndices.Num(), PersonalityCount);
	TestEqual(TEXT("An empty list picks none"),
	          WorldEnemyPersonalityRules::SelectPersonalityIndexForSeed(1, 0), static_cast<int32>(INDEX_NONE));
	return true;
}

#endif
