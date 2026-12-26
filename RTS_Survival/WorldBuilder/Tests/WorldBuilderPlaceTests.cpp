// Copyright (C) Bas Blokzijl - All rights reserved.

// Actions that find their place in the match: random places, the closest place on a line and the places of units.

#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderPlaceTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using EPlace = EWorldBuilderPlaceKind;
	using ENear = EWorldBuilderNearKind;
	using EType = EWorldBuilderSearchType;
	using EState = EWorldBuilderSearchState;
	using EPick = EWorldBuilderSearchPick;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 PlaceVersion = 10;
	const FName TestUnit(TEXT("test_unit"));

	/** A mission with a circle, two points and guards. */
	struct FPlaceMap
	{
		TSharedRef<FWorldBuilderDocument> Map;
		int32 Region = INDEX_NONE;
		int32 West = INDEX_NONE;
		int32 East = INDEX_NONE;
		int32 Guards = INDEX_NONE;

		FPlaceMap()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Region = AddPoint(TEXT("Village"), FVector2D(9000.0, 9000.0));
			Map->Mission.Points.Last().Shape = EWorldBuilderRegionShape::Circle;
			Map->Mission.Points.Last().HalfSize = FVector2D(1000.0, 1000.0);
			West = AddPoint(TEXT("West"), FVector2D(5000.0, 5000.0));
			East = AddPoint(TEXT("East"), FVector2D(9000.0, 5000.0));
			FWorldBuilderGroup& Force = Map->Mission.Groups.AddDefaulted_GetRef();
			Force.Key = Guards = Map->TakeKey();
			Force.Type = EWorldBuilderGroupType::Guard;
			Force.Position = FVector2D(7000.0, 7000.0);
			Force.Units = {{TestUnit, 1}};
			FWorldBuilderObjective& Objective = Map->Mission.Objectives.AddDefaulted_GetRef();
			Objective.Kind = EWorldBuilderObjectiveKind::Survive;
			Objective.Minutes = 2.f;
		}

		int32 AddPoint(const TCHAR* const Name, const FVector2D& Position) const
		{
			FWorldBuilderPoint& Point = Map->Mission.Points.AddDefaulted_GetRef();
			Point.Key = Map->TakeKey();
			Point.Name = Name;
			Point.Position = Position;
			return Point.Key;
		}

		/** @return An action whose place is found in this way, with everything that it needs. */
		FWorldBuilderStatement MakeAction(const EPlace Kind, const ENear Near = ENear::Point) const
		{
			FWorldBuilderStatement Action = WorldBuilderStatements::Make(EKind::CreateUnits);
			Action.Side = EWorldBuilderTriggerSide::Enemy;
			Action.UnitId = TestUnit;
			Action.PointKey = Kind == EPlace::RandomInRegion ? Region : West;
			Action.Place.Kind = Kind;
			Action.Place.SecondKey = East;
			Action.Place.Near = Near;
			Action.Place.NearKey = Region;
			Action.Place.UnitKey = Guards;
			Action.Place.Side = EWorldBuilderTriggerSide::Enemy;
			return Action;
		}

		/** @return One action for every way to find a place, also those that search. */
		TArray<FWorldBuilderStatement> MakeAll() const
		{
			TArray<FWorldBuilderStatement> Actions;
			for (int32 Kind = 0; Kind < static_cast<int32>(EPlace::Count); ++Kind)
			{
				Actions.Add(MakeAction(static_cast<EPlace>(Kind)));
			}
			Actions.Add(MakeAction(EPlace::ClosestOnLine, ENear::PlacedUnit));
			FWorldBuilderStatement& Search = Actions.Add_GetRef(MakeAction(EPlace::ClosestOnLine, ENear::FoundUnit));
			Search.Place.Type = EType::OneUnit;
			Search.Place.UnitId = TestUnit;
			Search.Place.RegionKey = Region;
			Search.Place.State = EState::Fighting;
			Search.Place.MaxHealthPercent = 40;
			Search.Place.Pick = EPick::Nearest;
			return Actions;
		}
	};

	UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderUnitEntry& Unit = Catalog->Units.AddDefaulted_GetRef();
		Unit.Id = TestUnit;
		Unit.DisplayName = FText::FromString(TEXT("Test tank"));
		Unit.bIsForPlayer = true;
		return *Catalog;
	}

	int32 ReadVersionOf(const TArray<uint8>& File)
	{
		// Behind the four letters of the kind of file.
		int32 Version = 0;
		FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		return Version;
	}

	FString ListProblems(const FWorldBuilderDocument& Map, const UWorldBuilderCatalog& Catalog)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(Map, Catalog))
		{
			Problems += Found.Issue.Text.ToString() + TEXT(" ");
		}
		return Problems;
	}

	TArray<EField> ListFields(const FWorldBuilderStatement& Statement)
	{
		TArray<EField> Fields;
		WorldBuilderStatements::ForEachField(Statement, [&Fields](const FWorldBuilderFieldInfo& Info) { Fields.Add(Info.Field); });
		return Fields;
	}

	/** Notes what the runner lets the match do. */
	class FPlaceWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		TArray<FWorldBuilderStatement> Done;
		int32 Begins = 0;

		virtual void NoteBegin(const int32 Trigger, const EWorldBuilderTriggerPart Part) override { ++Begins; }

		int32 Units = 0;
		int32 LastCause = INDEX_NONE;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return Units; }
		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 0; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 NoteCause(const FWorldBuilderStatement&, int32) override { return --LastCause; }
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement);
			return INDEX_NONE;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRandomPlaceTest, "RTS.WorldBuilder.PlacesRandom", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderRandomPlaceTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	constexpr int32 Throws = 4000;
	FRandomStream Random(Seed);
	FWorldBuilderPoint Circle;
	Circle.Position = FVector2D(5000.0, -2000.0);
	Circle.Shape = EWorldBuilderRegionShape::Circle;
	Circle.HalfSize = FVector2D(1000.0, 1000.0);
	FWorldBuilderPoint Box = Circle;
	Box.Shape = EWorldBuilderRegionShape::Box;
	Box.HalfSize = FVector2D(3000.0, 500.0);
	const FVector2D Start(100.0, 200.0);
	const FVector2D End(4100.0, 3200.0);
	const double Length = FVector2D::Distance(Start, End);
	int32 Outside = 0;
	int32 InHalfRadius = 0;
	int32 InWest = 0;
	int32 OffLine = 0;
	int32 InFirstHalf = 0;
	for (int32 Throw = 0; Throw < Throws; ++Throw)
	{
		const FVector2D InCircle = WorldBuilderPlaces::GetRandomIn(Circle, Random);
		const FVector2D InBox = WorldBuilderPlaces::GetRandomIn(Box, Random);
		const FVector2D Between = WorldBuilderPlaces::GetRandomBetween(Start, End, Random);
		Outside += Circle.GetContains(InCircle) && Box.GetContains(InBox) ? 0 : 1;
		InHalfRadius += FVector2D::Distance(InCircle, Circle.Position) < Circle.HalfSize.X / 2.0 ? 1 : 0;
		InWest += InBox.X < Box.Position.X ? 1 : 0;
		OffLine += FMath::IsNearlyEqual(FVector2D::Distance(Start, Between) + FVector2D::Distance(Between, End), Length, 0.01) ? 0 : 1;
		InFirstHalf += FVector2D::Distance(Start, Between) < Length / 2.0 ? 1 : 0;
	}
	const auto GetShare = [](const int32 Count) { return static_cast<double>(Count) / Throws; };
	constexpr double Tolerance = 0.04;
	TestEqual(TEXT("Random places stay in their region"), Outside, 0);
	// A quarter of the area lies within half the radius.
	TestEqual(TEXT("They are spread over the whole circle"), GetShare(InHalfRadius), 0.25, Tolerance);
	TestEqual(TEXT("And over the whole box"), GetShare(InWest), 0.5, Tolerance);
	TestEqual(TEXT("Between two points means on the line"), OffLine, 0);
	TestEqual(TEXT("Anywhere on it"), GetShare(InFirstHalf), 0.5, Tolerance);
	FWorldBuilderPoint Plain;
	Plain.Position = Start;
	TestEqual(TEXT("A point has only its own place"), WorldBuilderPlaces::GetRandomIn(Plain, Random), Start);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLinePlaceTest, "RTS.WorldBuilder.PlacesOnLine", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderLinePlaceTest::RunTest(const FString&)
{
	const FVector2D Start(0.0, 0.0);
	const FVector2D End(1000.0, 1000.0);
	const auto Test = [&](const TCHAR* const What, const FVector2D& Target, const FVector2D& Wanted)
	{
		TestTrue(What, WorldBuilderPlaces::GetClosestOnLine(Start, End, Target).Equals(Wanted, 0.01));
	};
	Test(TEXT("Straight beside the line"), FVector2D(0.0, 1000.0), FVector2D(500.0, 500.0));
	Test(TEXT("On the line"), FVector2D(250.0, 250.0), FVector2D(250.0, 250.0));
	Test(TEXT("Before the start"), FVector2D(-900.0, 100.0), Start);
	Test(TEXT("Behind the end"), FVector2D(5000.0, 900.0), End);
	TestEqual(TEXT("A line without a length"), WorldBuilderPlaces::GetClosestOnLine(End, End, Start), End);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderUnitSearchTest, "RTS.WorldBuilder.PlacesOfUnits", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderUnitSearchTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	const FWorldBuilderPoint* const Region = Maker.Map->Mission.FindRegion(Maker.Region);
	const TArray<FWorldBuilderFoundUnit> Units = {
		{FVector2D(9100.0, 9000.0), EWorldBuilderUnitKind::Infantry, NAME_None, 100.f, false},
		{FVector2D(9900.0, 9000.0), EWorldBuilderUnitKind::LightTanks, TestUnit, 30.f, true},
		{FVector2D(100.0, 100.0), EWorldBuilderUnitKind::HeavyTanks, NAME_None, 60.f, true},
		{FVector2D(200.0, 100.0), {}, NAME_None, 100.f, false}
	};
	/** @return Which of the units fit, as a word of their numbers. */
	const auto ListFitting = [&Units](const FWorldBuilderPlace& Search, const FWorldBuilderPoint* const Where)
	{
		FString Fitting;
		for (int32 Index = 0; Index < Units.Num(); ++Index)
		{
			Fitting += WorldBuilderPlaces::GetFits(Search, Where, Units[Index]) ? FString::FromInt(Index) : FString();
		}
		return Fitting;
	};
	FWorldBuilderPlace Search;
	TestEqual(TEXT("Every unit"), ListFitting(Search, nullptr), FString(TEXT("0123")));
	TestEqual(TEXT("Those in a region"), ListFitting(Search, Region), FString(TEXT("01")));
	Search.State = EState::Fighting;
	TestEqual(TEXT("Those in a fight"), ListFitting(Search, nullptr), FString(TEXT("12")));
	Search.State = EState::NotFighting;
	TestEqual(TEXT("Those not in a fight"), ListFitting(Search, nullptr), FString(TEXT("03")));
	Search.State = EState::Any;
	Search.MaxHealthPercent = 60;
	TestEqual(TEXT("Those with little health"), ListFitting(Search, nullptr), FString(TEXT("12")));
	Search.MaxHealthPercent = 100;
	const TArray<TPair<EType, FString>> Types = {
		{EType::Infantry, TEXT("0")}, {EType::LightTanks, TEXT("1")}, {EType::HeavyTanks, TEXT("2")}, {EType::Aircraft, TEXT("")}
	};
	for (const TPair<EType, FString>& Type : Types)
	{
		Search.Type = Type.Key;
		TestEqual(FString::Printf(TEXT("Type %d"), static_cast<int32>(Type.Key)), ListFitting(Search, nullptr), Type.Value);
	}
	Search.Type = EType::OneUnit;
	TestEqual(TEXT("Without a unit nothing fits"), ListFitting(Search, nullptr), FString());
	Search.UnitId = TestUnit;
	TestEqual(TEXT("One type of unit"), ListFitting(Search, nullptr), FString(TEXT("1")));

	FRandomStream Random(Seed);
	const auto PickBy = [&](const EPick Pick, const FVector2D& Near = FVector2D(0.0, 0.0))
	{
		Search.Pick = Pick;
		return WorldBuilderPlaces::Pick(Search, Units, Near, Random);
	};
	TestEqual(TEXT("The most damaged"), PickBy(EPick::MostDamaged), 1);
	TestEqual(TEXT("The least damaged"), PickBy(EPick::LeastDamaged), 0);
	TestEqual(TEXT("The nearest"), PickBy(EPick::Nearest), 2);
	TestEqual(TEXT("The nearest to another place"), PickBy(EPick::Nearest, FVector2D(9000.0, 9000.0)), 0);
	TSet<int32> Picked;
	constexpr int32 Tries = 200;
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		Picked.Add(PickBy(EPick::Random));
	}
	TestTrue(TEXT("A random one is any of them"), Picked.Num() == Units.Num() && not Picked.Contains(INDEX_NONE));
	TestEqual(TEXT("Nobody there"), WorldBuilderPlaces::Pick(Search, {}, FVector2D::ZeroVector, Random), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceFieldTest, "RTS.WorldBuilder.PlaceFields", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceFieldTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	const auto GetHas = [](const FWorldBuilderStatement& Action, const TArray<EField>& Wanted, const TArray<EField>& Unwanted)
	{
		const TArray<EField> Fields = ListFields(Action);
		return not Wanted.ContainsByPredicate([&Fields](const EField Field) { return not Fields.Contains(Field); })
			&& not Unwanted.ContainsByPredicate([&Fields](const EField Field) { return Fields.Contains(Field); });
	};
	TestTrue(TEXT("A plain point is as it was"), GetHas(Maker.MakeAction(EPlace::Point), {EField::Place, EField::Unit}, {EField::PlaceKind}));
	TestTrue(TEXT("In a region"), GetHas(Maker.MakeAction(EPlace::RandomInRegion), {EField::PlaceKind, EField::Region}, {EField::Place}));
	TestTrue(TEXT("Between points"), GetHas(Maker.MakeAction(EPlace::RandomBetween), {EField::Place, EField::SecondPoint}, {EField::NearKind}));
	TestTrue(TEXT("On a line near a point"), GetHas(Maker.MakeAction(EPlace::ClosestOnLine), {EField::NearKind, EField::NearPoint},
	                                                {EField::PlacedUnit, EField::SearchSide}));
	TestTrue(TEXT("On a line near a unit"), GetHas(Maker.MakeAction(EPlace::ClosestOnLine, ENear::PlacedUnit), {EField::PlacedUnit},
	                                               {EField::NearPoint, EField::SearchSide}));
	TestTrue(TEXT("Of a unit that fits"), GetHas(Maker.MakeAction(EPlace::FoundUnit), {EField::SearchSide, EField::SearchType, EField::SearchPick},
	                                             {EField::SearchUnit, EField::NearPoint, EField::Place}));
	TestTrue(TEXT("The nearest of one type"), GetHas(Maker.MakeAll().Last(), {EField::SearchUnit, EField::NearPoint, EField::SearchHealth}, {}));
	TestEqual(TEXT("The same place needs only its kind"), ListFields(Maker.MakeAction(EPlace::SameAsBefore)).Num(),
	          ListFields(Maker.MakeAction(EPlace::Point)).Num());
	FWorldBuilderStatement Search = Maker.MakeAction(EPlace::FoundUnit);
	TestTrue(TEXT("Without a region it looks at the whole map"), WorldBuilderStatements::GetIsComplete(Search));
	Search.Place.Type = EType::OneUnit;
	TestFalse(TEXT("It needs a unit"), WorldBuilderStatements::GetIsComplete(Search));
	FWorldBuilderStatement Between = Maker.MakeAction(EPlace::RandomBetween);
	Between.Place.SecondKey = INDEX_NONE;
	TestFalse(TEXT("And a line a second end"), WorldBuilderStatements::GetIsComplete(Between));
	TestTrue(TEXT("Its first end can still be used"), WorldBuilderStatements::GetNames(Between, EField::Place, Maker.West));
	TestTrue(TEXT("The second end is found by the uses of a point"),
	         WorldBuilderStatements::GetNames(Maker.MakeAction(EPlace::RandomBetween), EField::Place, Maker.East));
	TestFalse(TEXT("What the kind does not use is not"), WorldBuilderStatements::GetNames(Maker.MakeAction(EPlace::Point), EField::Place, Maker.East));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceFileTest, "RTS.WorldBuilder.PlaceFile", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	FWorldBuilderMission& Mission = Maker.Map->Mission;
	const FWorldBuilderStatement Start = MakeStatement(EKind::MatchStarts);
	FWorldBuilderStatement Plain = Maker.MakeAction(EPlace::Point);
	Plain.Place = FWorldBuilderPlace();
	Mission.Triggers = {MakeTrigger(1, {Start}, {Plain})};
	TestTrue(TEXT("Plain points are still for older games"), ReadVersionOf(Maker.Map->ToBytes()) < PlaceVersion);

	Mission.Triggers = {MakeTrigger(1, {Start}, Maker.MakeAll())};
	const TArray<uint8> File = Maker.Map->ToBytes();
	TestEqual(TEXT("The new places are not"), ReadVersionOf(File), PlaceVersion);
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(File, Error);
	if (not TestTrue(TEXT("The map is read again: ") + Error.ToString(), Loaded.IsValid()))
	{
		return false;
	}
	// Everything has a new key, so the names have to match.
	const TArray<FWorldBuilderStatement>& Before = Mission.Triggers[0].Actions;
	const TArray<FWorldBuilderStatement>& After = Loaded->Mission.Triggers[0].Actions;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	TestEqual(TEXT("Every action comes back"), After.Num(), Before.Num());
	for (int32 Index = 0; Index < FMath::Min(Before.Num(), After.Num()); ++Index)
	{
		const FString Old = WorldBuilderStatementTexts::GetSentence(*Maker.Map, Catalog, Before[Index]).ToString();
		TestEqual(TEXT("The same line"), WorldBuilderStatementTexts::GetSentence(*Loaded, Catalog, After[Index]).ToString(), Old);
		TestTrue(Old + TEXT(" is complete"), WorldBuilderStatements::GetIsComplete(After[Index]));
	}
	const FWorldBuilderPlace& Search = After.Last().Place;
	TestTrue(TEXT("All of a search comes back"), Search.Type == EType::OneUnit && Search.UnitId == TestUnit && Search.State == EState::Fighting
	         && Search.MaxHealthPercent == 40 && Search.Pick == EPick::Nearest && Search.Side == EWorldBuilderTriggerSide::Enemy);
	const TSharedPtr<FWorldBuilderDocument> Again = FWorldBuilderDocument::FromBytes(Loaded->ToBytes(), Error);
	TestTrue(TEXT("Saving again gives the same"), Again.IsValid() && Again->Mission == Loaded->Mission);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceDamageTest, "RTS.WorldBuilder.PlaceDamage", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceDamageTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	FWorldBuilderMission& Mission = Maker.Map->Mission;
	TArray<FWorldBuilderStatement> All = Maker.MakeAll();
	Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, All)};
	TArray<uint8> File;
	FMemoryWriter Writer(File);
	WorldBuilderTriggerFile::SerializeStatements(Writer, All, EWorldBuilderStatementRole::Action);
	// The engine complains about a damaged yes or no.
	constexpr int32 AnyNumber = 0;
	AddExpectedMessagePlain(TEXT("Invalid boolean encountered"), EAutomationExpectedMessageFlags::Contains, AnyNumber);
	FRandomStream Random(Seed);
	constexpr int32 Tries = 4000;
	int32 Wrong = 0;
	int32 Read = 0;
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		TArray<uint8> Damaged = File;
		Damaged[Random.RandRange(0, Damaged.Num() - 1)] = static_cast<uint8>(Random.RandRange(0, MAX_uint8));
		FMemoryReader Reader(Damaged);
		TArray<FWorldBuilderStatement> Actions;
		WorldBuilderTriggerFile::SerializeStatements(Reader, Actions, EWorldBuilderStatementRole::Action);
		Read += Reader.IsError() ? 0 : 1;
		for (const FWorldBuilderStatement& Action : Actions)
		{
			const FWorldBuilderPlace& Place = Action.Place;
			const bool bIsRight = Place.Kind < EPlace::Count && Place.Near < ENear::Count && Place.Type < EType::Count
				&& Place.State < EState::Count && Place.Pick < EPick::Count && Place.Side < EWorldBuilderTriggerSide::Count;
			Wrong += bIsRight ? 0 : 1;
		}
	}
	TestTrue(TEXT("Some damage does not stop the reading"), Read > 0 && Read < Tries);
	TestEqual(TEXT("A damaged file never gives an impossible place"), Wrong, 0);

	Mission.Points.Reset();
	Mission.Groups.Reset();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Empty = FWorldBuilderDocument::FromBytes(Maker.Map->ToBytes(), Error);
	if (TestTrue(TEXT("It is read without its points: ") + Error.ToString(), Empty.IsValid()))
	{
		const TArray<FWorldBuilderStatement>& Actions = Empty->Mission.Triggers[0].Actions;
		TestTrue(TEXT("What is not on the map is empty"), not Actions.ContainsByPredicate([](const FWorldBuilderStatement& Action)
		{
			return Action.PointKey != INDEX_NONE || Action.Place.SecondKey != INDEX_NONE || Action.Place.NearKey != INDEX_NONE
				|| Action.Place.UnitKey != INDEX_NONE || (Action.Place.RegionKey != INDEX_NONE && Action.Place.RegionKey != WorldBuilderFields::LostRegion);
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceTextTest, "RTS.WorldBuilder.PlaceTexts", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const auto TestPart = [&](const FWorldBuilderStatement& Action, const TCHAR* const Wanted)
	{
		const FWorldBuilderSentencePart* Part = nullptr;
		const TArray<FWorldBuilderSentencePart> Parts = WorldBuilderStatementTexts::GetParts(*Maker.Map, Catalog, Action);
		for (const FWorldBuilderSentencePart& Each : Parts)
		{
			Part = Each.Field == EField::PlaceKind ? &Each : Part;
		}
		if (TestNotNull(FString(TEXT("The line has the place: ")) + Wanted, Part))
		{
			TestEqual(TEXT("The place in words"), Part->Text.ToString(), FString(Wanted));
			TestEqual(TEXT("Nothing is missing"), Part->bIsEmpty, false);
		}
	};
	TestPart(Maker.MakeAction(EPlace::RandomInRegion), TEXT("a random place in Village"));
	TestPart(Maker.MakeAction(EPlace::RandomBetween), TEXT("a random place between West and East"));
	TestPart(Maker.MakeAction(EPlace::ClosestOnLine), TEXT("the place on the line from West to East that is closest to Village"));
	TestPart(Maker.MakeAction(EPlace::SameAsBefore), TEXT("the same place as before"));
	FWorldBuilderStatement Broken = Maker.MakeAction(EPlace::RandomBetween);
	Broken.Place.SecondKey = INDEX_NONE;
	const TArray<FWorldBuilderSentencePart> Parts = WorldBuilderStatementTexts::GetParts(*Maker.Map, Catalog, Broken);
	TestTrue(TEXT("What is missing shows"), Parts.ContainsByPredicate([](const FWorldBuilderSentencePart& Part)
	{
		return Part.Field == EField::PlaceKind && Part.bIsEmpty;
	}));
	for (const FWorldBuilderStatement& Action : Maker.MakeAll())
	{
		AddInfo(WorldBuilderStatementTexts::GetSentence(*Maker.Map, Catalog, Action).ToString());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceCheckTest, "RTS.WorldBuilder.PlaceCheck", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const auto Judge = [&](const TArray<FWorldBuilderStatement>& Actions)
	{
		Maker.Map->Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)};
		return ListProblems(*Maker.Map, Catalog);
	};
	TestEqual(TEXT("Every way to find a place works"), Judge(Maker.MakeAll()), FString());
	TestFalse(TEXT("The same place needs one before it"), Judge({Maker.MakeAction(EPlace::SameAsBefore)}).IsEmpty());
	FWorldBuilderStatement Broken = Maker.MakeAction(EPlace::ClosestOnLine);
	Broken.Place.NearKey = INDEX_NONE;
	TestFalse(TEXT("A line needs something to be close to"), Judge({Broken}).IsEmpty());
	FWorldBuilderStatement Short = Maker.MakeAction(EPlace::RandomBetween);
	Short.Place.SecondKey = Short.PointKey;
	TestFalse(TEXT("A line with one point is no line"), Judge({Short}).IsEmpty());
	FWorldBuilderStatement Cause = Maker.MakeAction(EPlace::ClosestOnLine);
	Cause.Place.NearKey = WorldBuilderFields::Cause;
	TestFalse(TEXT("The start of the match is about no unit"), Judge({Cause}).IsEmpty());
	Maker.Map->Mission.Triggers[0].Events = {MakeStatement(EKind::UnitsEnter, Maker.Region)};
	TestEqual(TEXT("Units that enter a region are"), ListProblems(*Maker.Map, Catalog), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceEditorTest, "RTS.WorldBuilder.PlaceCommands", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceEditorTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Maker.Map, Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	Commands.AddTrigger();
	TestTrue(TEXT("A new action"), Commands.AddStatement(EKind::CreateUnits) && Commands.GetStatement()->Place == FWorldBuilderPlace());
	const auto Choose = [&Commands](const EPlace Kind, const ENear Near, const EType Type)
	{
		Commands.EditStatement(FText::GetEmpty(), [&](FWorldBuilderStatement& Changed)
		{
			Changed.Place.Kind = Kind;
			Changed.Place.Near = Near;
			Changed.Place.Type = Type;
			Commands.FillPlace(Changed);
		});
		return *Commands.GetStatement();
	};
	const FWorldBuilderStatement InRegion = Choose(EPlace::RandomInRegion, ENear::Point, EType::Any);
	TestEqual(TEXT("It gets a region"), InRegion.PointKey, Maker.Region);
	const FWorldBuilderStatement Between = Choose(EPlace::RandomBetween, ENear::Point, EType::Any);
	TestTrue(TEXT("Two different points"), WorldBuilderStatements::GetIsComplete(Between) && Between.PointKey != Between.Place.SecondKey);
	TestTrue(TEXT("Something to be close to"), WorldBuilderStatements::GetIsComplete(Choose(EPlace::ClosestOnLine, ENear::Point, EType::Any)));
	TestEqual(TEXT("A unit on the map"), Choose(EPlace::PlacedUnit, ENear::Point, EType::Any).Place.UnitKey, Maker.Guards);
	const FWorldBuilderStatement Search = Choose(EPlace::FoundUnit, ENear::Point, EType::OneUnit);
	TestTrue(TEXT("A type of unit, on the whole map"), Search.Place.UnitId == TestUnit && Search.Place.RegionKey == INDEX_NONE);

	const TArray<FWorldBuilderStatement>& Actions = Commands.GetTrigger()->Actions;
	TestFalse(TEXT("The first action has none before it"), WorldBuilderTriggerChoices::GetOffersSamePlace(Actions, 0));
	TestTrue(TEXT("The next one has"), WorldBuilderTriggerChoices::GetOffersSamePlace(Actions, 1));
	const TArray<FWorldBuilderTriggerChoice> Regions = WorldBuilderTriggerChoices::List(*Maker.Map, Catalog, EField::SearchRegion);
	TestTrue(TEXT("The whole map is the first choice"), Regions.Num() == 2 && Regions[0].Key == INDEX_NONE && Regions[1].Key == Maker.Region);
	TestEqual(TEXT("A line can end at any point"), WorldBuilderTriggerChoices::List(*Maker.Map, Catalog, EField::SecondPoint).Num(), 3);

	(void)Choose(EPlace::RandomBetween, ENear::Point, EType::Any);
	const int32 Second = Commands.GetStatement()->Place.SecondKey;
	Editor.Edit(FText::GetEmpty(), [Second](FWorldBuilderMission& Mission)
	{
		Mission.Points.RemoveAll([Second](const FWorldBuilderPoint& Point) { return Point.Key == Second; });
		WorldBuilderTriggers::ForgetMissing(Mission);
	});
	TestEqual(TEXT("A deleted point leaves an empty value"), Commands.GetStatement()->Place.SecondKey, static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceRunTest, "RTS.WorldBuilder.PlaceRuns", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceRunTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	FWorldBuilderStatement Near = Maker.MakeAction(EPlace::ClosestOnLine);
	Near.Place.NearKey = WorldBuilderFields::Cause;
	FWorldBuilderStatement Of = Maker.MakeAction(EPlace::PlacedUnit);
	Of.Place.UnitKey = WorldBuilderFields::Cause;
	FPlaceWorld World;
	FWorldBuilderTriggerRunner Runner({
		MakeTrigger(1, {MakeStatement(EKind::UnitsEnter, Maker.Region)}, {Near, Of, Maker.MakeAction(EPlace::SameAsBefore)})
	}, World, Seed, {});
	Runner.Advance(1.f);
	TestEqual(TEXT("Nobody is there yet"), World.Done.Num(), 0);
	World.Units = 1;
	Runner.Advance(1.f);
	TestEqual(TEXT("The match hears once that they begin"), World.Begins, 1);
	if (TestEqual(TEXT("Every action runs"), World.Done.Num(), 3))
	{
		TestEqual(TEXT("The line is close to the unit that set it off"), World.Done[0].Place.NearKey, World.LastCause);
		TestTrue(TEXT("Its ends stay the same"), World.Done[0].PointKey == Maker.West && World.Done[0].Place.SecondKey == Maker.East);
		TestEqual(TEXT("The place is that of the unit"), World.Done[1].Place.UnitKey, World.LastCause);
		TestEqual(TEXT("The match knows the place before"), World.Done[2].Place.Kind, EPlace::SameAsBefore);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceLostTest, "RTS.WorldBuilder.PlaceLost", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceLostTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	FWorldBuilderMission& Mission = Maker.Map->Mission;
	FWorldBuilderStatement Search = Maker.MakeAction(EPlace::FoundUnit);
	const FWorldBuilderStatement Everywhere = Search;
	Search.Place.RegionKey = Maker.Region;
	Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {Search, Everywhere})};
	TestEqual(TEXT("Both are right"), ListProblems(*Maker.Map, Catalog), FString());
	Mission.Points.RemoveAll([&Maker](const FWorldBuilderPoint& Point) { return Point.Key == Maker.Region; });
	WorldBuilderTriggers::ForgetMissing(Mission);
	const TArray<FWorldBuilderStatement>& Actions = Mission.Triggers[0].Actions;
	TestFalse(TEXT("A search in a deleted region is not one of the whole map"), WorldBuilderStatements::GetIsComplete(Actions[0]));
	TestTrue(TEXT("One of the whole map stays"), Actions[1] == Everywhere);
	TestFalse(TEXT("The check says so"), ListProblems(*Maker.Map, Catalog).IsEmpty());

	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Read = FWorldBuilderDocument::FromBytes(Maker.Map->ToBytes(), Error);
	TestTrue(TEXT("Also after the map is loaded again"), Read.IsValid() && Read->Mission.Triggers.Num() == 1
	         && not WorldBuilderStatements::GetIsComplete(Read->Mission.Triggers[0].Actions[0])
	         && WorldBuilderStatements::GetIsComplete(Read->Mission.Triggers[0].Actions[1]));

	FWorldBuilderStatement Changed = Maker.MakeAction(EPlace::PlacedUnit);
	WorldBuilderStatements::ForgetHiddenPlace(Changed);
	TestTrue(TEXT("Only what the action uses is left"), Changed.Place.UnitKey == Maker.Guards && Changed.PointKey == INDEX_NONE
	         && Changed.Place.SecondKey == INDEX_NONE && Changed.Place.NearKey == INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPlaceBranchTest, "RTS.WorldBuilder.PlaceBranches", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderPlaceBranchTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	const FWorldBuilderStatement Throw = Maker.MakeAction(EPlace::RandomInRegion);
	const FWorldBuilderStatement Same = Maker.MakeAction(EPlace::SameAsBefore);
	const TArray<FWorldBuilderStatement> Marks = WorldBuilderBlocks::MakeEmpty();
	TArray<FWorldBuilderStatement> Actions = {Marks[0], Marks[1], Throw, Marks[2], Same, Marks[3], Same};
	TestFalse(TEXT("What stands under Then has no place for Else"), WorldBuilderTriggerChoices::GetOffersSamePlace(Actions, 4));
	TestTrue(TEXT("Behind the If it may have one"), WorldBuilderTriggerChoices::GetOffersSamePlace(Actions, 6));
	Actions.Insert(Throw, 0);
	TestTrue(TEXT("Above the If is fine for both"), WorldBuilderTriggerChoices::GetOffersSamePlace(Actions, 5));

	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const auto MakeMark = [&Maker](const EKind Kind, const EPlace Place)
	{
		FWorldBuilderStatement Action = Maker.MakeAction(Place);
		Action.Kind = Kind;
		return Action;
	};
	const FWorldBuilderStatement Mark = MakeMark(EKind::MarkPlace, EPlace::PlacedUnit);
	const FWorldBuilderStatement Unmark = MakeMark(EKind::UnmarkPlace, EPlace::PlacedUnit);
	TArray<FWorldBuilderTrigger>& Triggers = Maker.Map->Mission.Triggers;
	Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {Mark, Unmark})};
	TestEqual(TEXT("A trigger can remove its own mark"), ListProblems(*Maker.Map, Catalog), FString());
	Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {Mark}), MakeTrigger(2, {MakeStatement(EKind::MatchStarts)}, {Unmark})};
	TestFalse(TEXT("That of another trigger only at a point"), ListProblems(*Maker.Map, Catalog).IsEmpty());
	Triggers[0].Actions = {MakeMark(EKind::MarkPlace, EPlace::Point)};
	Triggers[1].Actions = {MakeMark(EKind::UnmarkPlace, EPlace::Point)};
	TestEqual(TEXT("Such as here"), ListProblems(*Maker.Map, Catalog), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderNewObjectiveTest, "RTS.WorldBuilder.ObjectiveFilledOut", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderNewObjectiveTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	FWorldBuilderMission& Mission = Maker.Map->Mission;
	FWorldBuilderObjective& Objective = Mission.Objectives.AddDefaulted_GetRef();
	Objective.Kind = EWorldBuilderObjectiveKind::ByTrigger;
	Objective.Title = TEXT("Hold the bridge");
	FWorldBuilderTrigger Made = WorldBuilderObjectiveTriggers::Make(Mission, 1);
	TestTrue(TEXT("The title comes first"), Made.Actions.Num() == 2 && Made.Actions[0].Kind == EKind::SetThisTitle
	         && Made.Actions[0].Text == TEXT("Hold the bridge"));
	TestTrue(TEXT("The description is right below it"), Made.Actions.Num() == 2 && Made.Actions[1].Kind == EKind::SetThisDescription
	         && Made.Actions[1].Text == TEXT("Description"));
	TestTrue(TEXT("The objective is completed"), Made.Complete.Actions.Num() == 1 && Made.Complete.Actions[0].Kind == EKind::CompleteThisObjective);
	TestTrue(TEXT("Or it fails"), Made.Fail.Actions.Num() == 1 && Made.Fail.Actions[0].Kind == EKind::FailThisObjective);
	TestFalse(TEXT("But not without a condition"), WorldBuilderObjectiveTriggers::GetIsReady(Made, EWorldBuilderTriggerPart::Fail));

	Made.Id = 1;
	FWorldBuilderStatement Later = MakeStatement(EKind::TimeIsAfter);
	Later.Minutes = 1.f;
	Made.Complete.Conditions = {Later};
	Mission.Triggers = {Made};
	TestEqual(TEXT("An objective that cannot fail is no problem"), ListProblems(*Maker.Map, Catalog), FString());
	Mission.Triggers[0].Fail.Actions.Add(MakeMessage(TEXT("Oh")));
	TestFalse(TEXT("More actions without a condition are"), ListProblems(*Maker.Map, Catalog).IsEmpty());
	Mission.Triggers[0].Fail.Conditions = {Later};
	TestTrue(TEXT("With one the objective can fail"),
	         WorldBuilderObjectiveTriggers::GetIsReady(Mission.Triggers[0], EWorldBuilderTriggerPart::Fail));
	Mission.Triggers.Reset();
	Objective.Description = TEXT("They must not cross.");
	TestEqual(TEXT("A description that is there is used"), WorldBuilderObjectiveTriggers::Make(Mission, 1).Actions[1].Text,
	          FString(TEXT("They must not cross.")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderDuplicateTest, "RTS.WorldBuilder.TriggerDuplicate", WorldBuilderPlaceTestsPrivate::Flags)

bool FWorldBuilderDuplicateTest::RunTest(const FString&)
{
	using namespace WorldBuilderPlaceTestsPrivate;
	const FPlaceMap Maker;
	FWorldBuilderMission& Mission = Maker.Map->Mission;
	Mission.Triggers = {
		MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(TEXT("One")), Maker.MakeAction(EPlace::RandomBetween)}),
		MakeTrigger(2, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(TEXT("Two"))})
	};
	const FWorldBuilderMission Before = Mission;
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Maker.Map, MakeCatalog(), [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	Commands.SelectNothing();
	TestFalse(TEXT("Nothing is chosen"), Commands.Duplicate());
	Commands.SelectTrigger(2);
	Commands.Copy();
	Commands.SelectTrigger(1);
	TestTrue(TEXT("The copy stands below the trigger and is chosen"), Commands.Duplicate() && Mission.Triggers.Num() == 3
	         && Mission.Triggers[1].Id == Commands.GetSelectedTrigger() && Mission.Triggers[1].Id != 1);
	TestTrue(TEXT("It is the same with another name"), Mission.Triggers[1].Actions == Mission.Triggers[0].Actions
	         && Mission.Triggers[1].Events == Mission.Triggers[0].Events && Mission.Triggers[1].Name == TEXT("Test 1 (copy)"));
	TestTrue(TEXT("What was copied before is still there"), Commands.Paste() && Commands.GetTrigger()->Name == TEXT("Test 2 (copy)"));
	History.Undo(*Maker.Map, Maker.Map->Terrain);
	History.Undo(*Maker.Map, Maker.Map->Terrain);
	Editor.CheckSelection();
	TestTrue(TEXT("It is one step back"), Mission == Before);
	Commands.SelectTrigger(1);
	Commands.SelectStatement({EWorldBuilderStatementRole::Action, 1, EWorldBuilderTriggerPart::Main});
	TestTrue(TEXT("A line gets its copy below it"), Commands.Duplicate() && Mission.Triggers[0].Actions.Num() == 3
	         && Mission.Triggers[0].Actions[2] == Mission.Triggers[0].Actions[1] && Commands.GetPlace().Index == 2);
	return true;
}

#endif
