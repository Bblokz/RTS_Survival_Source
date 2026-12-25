// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the map check: what it says about maps for two people, and that a correct map has no errors. SLOW: without a landscape the
// ground has one vertex for each centimetre, and the check looks at 16 million of them around each start. So few checks, on few starts.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack5MapCheckPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	void SetStarts(FWorldBuilderDocument& Map, const TArray<FVector2D>& Places)
	{
		Map.Header.Starts.Reset();
		for (const FVector2D& Place : Places)
		{
			Map.Header.Starts.AddDefaulted_GetRef().Position = Place;
		}
	}

	void SetCrystals(FWorldBuilderDocument& Map, const TArray<FVector2D>& Places)
	{
		Map.Objects.Reset();
		for (const FVector2D& Place : Places)
		{
			FWorldBuilderObject Crystal;
			Crystal.CatalogId = TEXT("radixite_crystal_attack");
			Crystal.Position = Place;
			(void)Map.AddObject(Crystal);
		}
	}

	TSharedRef<FWorldBuilderDocument> MakeMap(const EWorldBuilderMapType Type, const TArray<FVector2D>& Starts)
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = Type;
		SetStarts(*Map, Starts);
		return Map;
	}

	/** @return What the check says on flat ground. */
	TArray<FWorldBuilderIssue> Check(const FWorldBuilderDocument& Map)
	{
		UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>();
		Terrain->GetMutableData().Initialise(FIntPoint(4, 4), {TEXT("Ground")});
		const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		const auto GetRadiusCm = [](const FName) { return 100.f; };
		return WorldBuilderValidation::Check(Map, *Terrain, *Catalog, GetRadiusCm);
	}

	/** @param Place Only errors there; unset for all. */
	TArray<FString> ListErrors(const TArray<FWorldBuilderIssue>& Issues, const TOptional<FVector2D>& Place = {})
	{
		constexpr double ToleranceCm = 1.0;
		TArray<FString> Errors;
		for (const FWorldBuilderIssue& Issue : Issues)
		{
			const bool bIsThere = not Place.IsSet() || (Issue.Place.IsSet() && Issue.Place->Equals(Place.GetValue(), ToleranceCm));
			if (Issue.bIsError && bIsThere)
			{
				Errors.Add(Issue.Text.ToString());
			}
		}
		return Errors;
	}

	void TestErrors(FAutomationTestBase& Test, const TCHAR* const What, const TArray<FString>& Errors, const int32 Wanted)
	{
		Test.TestTrue(FString::Printf(TEXT("%s: %d errors instead of %d: %s"), What, Errors.Num(), Wanted, *FString::Join(Errors, TEXT(" | "))),
		              Errors.Num() == Wanted);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5WrongStartTest, "RTS.WorldBuilder.Attack5.CheckNamesTheRightStart",
	WorldBuilderAttack5MapCheckPrivate::Flags)

/** Start 1 has two crystals within 120 m that nobody else can reach. Start 2 has only one. A fourth crystal is out of reach for both. */
bool FWorldBuilderAttack5WrongStartTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5MapCheckPrivate;
	const FVector2D First(-10000.0, 0.0);
	const FVector2D Second(10000.0, 0.0);
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(EWorldBuilderMapType::Coop, {First, Second, FVector2D(0.0, 20000.0)});
	SetCrystals(*Map, {FVector2D(-1000.0, 0.0), FVector2D(-10000.0, -10000.0), FVector2D(-10000.0, 10500.0), FVector2D(-25000.0, -22000.0)});
	const TArray<FWorldBuilderIssue> Issues = Check(*Map);
	TestErrors(*this, TEXT("Start 2, which has one crystal in reach"), ListErrors(Issues, Second), 1);
	TestErrors(*this, TEXT("Start 1, which has two crystals of its own at 100 and 105 m"), ListErrors(Issues, First), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5SamePlaceTest, "RTS.WorldBuilder.Attack5.BothPlayersOnOnePlace",
	WorldBuilderAttack5MapCheckPrivate::Flags)

/** Two headquarters cannot stand in each other. "Critical" is what the header says of something that stands on a start. */
bool FWorldBuilderAttack5SamePlaceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5MapCheckPrivate;
	const FVector2D Place(-10000.0, 0.0);
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(EWorldBuilderMapType::Coop, {Place, Place, FVector2D(15000.0, 0.0)});
	SetCrystals(*Map, {FVector2D(-13000.0, 0.0), FVector2D(-13000.0, 3000.0), FVector2D(-10000.0, 4000.0), FVector2D(-10000.0, -4000.0)});
	const TArray<FWorldBuilderIssue> Issues = Check(*Map);
	TestTrue(TEXT("The check has an error about it"), not ListErrors(Issues, Place).IsEmpty());
	TestFalse(FString::Printf(TEXT("The lobby offers a map where both players start on the same spot. The check says: %s"),
	                          *FString::Join(ListErrors(Issues), TEXT(" | "))), WorldBuilderValidation::GetCanPlay(Issues));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5SmallCoopTest, "RTS.WorldBuilder.Attack5.SmallestCoopMapIsFine",
	WorldBuilderAttack5MapCheckPrivate::Flags)

bool FWorldBuilderAttack5SmallCoopTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5MapCheckPrivate;
	const FVector2D First(-15000.0, 0.0);
	const FVector2D Second(15000.0, 0.0);
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(EWorldBuilderMapType::Coop, {First, Second, FVector2D(0.0, 18000.0)});
	SetCrystals(*Map, {FVector2D(-15000.0, 5000.0), FVector2D(-15000.0, -5000.0), FVector2D(15000.0, 5000.0), FVector2D(15000.0, -5000.0)});
	const TArray<FWorldBuilderIssue> Fine = Check(*Map);
	TestErrors(*this, TEXT("Two players, an enemy and four crystals"), ListErrors(Fine), 0);
	TestTrue(TEXT("The smallest co-op map can be played"), WorldBuilderValidation::GetCanPlay(Fine));

	SetStarts(*Map, {First, Second});
	const TArray<FWorldBuilderIssue> NoEnemy = Check(*Map);
	TestErrors(*this, TEXT("Without a start for the enemy"), ListErrors(NoEnemy), 1);
	TestFalse(TEXT("A co-op map without a start for the enemy can be played"), WorldBuilderValidation::GetCanPlay(NoEnemy));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5SmallMapsTest, "RTS.WorldBuilder.Attack5.SmallestMissionAndSkirmishAreFine",
	WorldBuilderAttack5MapCheckPrivate::Flags)

/** Each smallest map has no errors, and exactly one when the one thing is missing that it cannot do without. */
bool FWorldBuilderAttack5SmallMapsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5MapCheckPrivate;
	const FVector2D Middle = FVector2D::ZeroVector;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(EWorldBuilderMapType::Mission, {Middle});
	FWorldBuilderObjective& Objective = Map->Mission.Objectives.AddDefaulted_GetRef();
	Objective.Kind = EWorldBuilderObjectiveKind::Survive;
	Objective.Title = TEXT("Hold out");
	Objective.Minutes = 5.f;
	const TArray<FWorldBuilderIssue> Mission = Check(*Map);
	TestErrors(*this, TEXT("A mission with one start and one objective"), ListErrors(Mission), 0);
	TestTrue(TEXT("The smallest mission can be played"), WorldBuilderValidation::GetCanPlay(Mission));

	// The same map as another kind: what it still has of the mission must not speak in the check of a skirmish map.
	Map->Header.Type = EWorldBuilderMapType::Skirmish;
	const TArray<FWorldBuilderIssue> OneStart = Check(*Map);
	TestErrors(*this, TEXT("A skirmish map with one start"), ListErrors(OneStart), 1);
	TestFalse(TEXT("A skirmish map with one start can be played"), WorldBuilderValidation::GetCanPlay(OneStart));

	SetStarts(*Map, {FVector2D(-10000.0, 0.0), FVector2D(10000.0, 0.0)});
	const TArray<FWorldBuilderIssue> Skirmish = Check(*Map);
	TestErrors(*this, TEXT("A skirmish map with two starts"), ListErrors(Skirmish), 0);
	TestTrue(TEXT("The smallest skirmish map can be played"), WorldBuilderValidation::GetCanPlay(Skirmish));
	return true;
}

#endif
