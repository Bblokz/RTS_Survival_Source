// Copyright (C) Bas Blokzijl - All rights reserved.

// Which events are about what has happened to a unit or what a player has done, without a match.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderHappened.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderStrikeAbilities.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"

namespace WorldBuilderHappenedTestsPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ESide = EWorldBuilderTriggerSide;
	using EType = EWorldBuilderSearchType;
	using EBuilt = EWorldBuilderBuiltKind;
	using EStage = EWorldBuilderStage;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 First = 1;
	constexpr int32 Second = FRTSMatchSlots::Guest;
	constexpr uint8 Enemy = 5;
	constexpr int32 RegionKey = 7;
	constexpr int32 OtherRegionKey = 8;
	constexpr double RegionCm = 1000.0;
	const FVector2D Outside(5000.0, 0.0);
	constexpr EStage Stages[] = {EStage::Started, EStage::Finished, EStage::Cancelled};

	void AddRegion(FWorldBuilderMission& Mission, const int32 Key, const FVector2D& Position)
	{
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = Key;
		Region.Position = Position;
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(RegionCm);
	}

	FWorldBuilderMission MakeMission()
	{
		FWorldBuilderMission Mission;
		AddRegion(Mission, RegionKey, FVector2D::ZeroVector);
		AddRegion(Mission, OtherRegionKey, Outside);
		return Mission;
	}

	/** @return A light tank of a player, in the middle of the first region. */
	FWorldBuilderSeenUnit MakeTank(const int32 Player)
	{
		FWorldBuilderSeenUnit Tank;
		Tank.Player = Player;
		Tank.Unit.Kind = EWorldBuilderUnitKind::LightTanks;
		Tank.Unit.bIsVehicle = true;
		return Tank;
	}

	FWorldBuilderHappened MakeHappened(const EKind Kind, const int32 Player, const EStage Stage = EStage::Finished)
	{
		FWorldBuilderHappened Happened;
		Happened.Kind = Kind;
		Happened.Stage = Stage;
		Happened.Seen.Player = Player;
		return Happened;
	}

	FWorldBuilderStatement MakeEvent(const EKind Kind, const EStage Stage = EStage::Finished)
	{
		FWorldBuilderStatement Event = WorldBuilderStatements::Make(Kind);
		Event.Side = ESide::Players;
		Event.Stage = Stage;
		return Event;
	}

	FTrainingOption MakeBuilding(const EWorldBuilderBuilding Building)
	{
		return FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(WorldBuilderUnitRules::GetGameBuilding(Building)));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderHappenedSidesTest, "RTS.WorldBuilder.HappenedSides", WorldBuilderHappenedTestsPrivate::Flags)

bool FWorldBuilderHappenedSidesTest::RunTest(const FString&)
{
	using namespace WorldBuilderHappenedTestsPrivate;
	const FWorldBuilderMission Mission = MakeMission();
	const auto TestSide = [&](const ESide Side, const bool bIsCoop, const TSet<int32>& Wanted)
	{
		const FWorldBuilderHappenedRules Rules(Mission, nullptr, bIsCoop, Enemy);
		FWorldBuilderPlace Search;
		Search.Side = Side;
		for (const int32 Player : {First, Second, static_cast<int32>(Enemy), static_cast<int32>(INDEX_NONE)})
		{
			TestEqual(FString::Printf(TEXT("Side %d, co-op %d, player %d"), static_cast<int32>(Side), bIsCoop, Player),
			          Rules.GetFits(MakeTank(Player), Search), Wanted.Contains(Player));
		}
	};
	constexpr bool bIsCoop = true;
	TestSide(ESide::Players, not bIsCoop, {First});
	TestSide(ESide::Players, bIsCoop, {First, Second});
	TestSide(ESide::FirstPlayer, bIsCoop, {First});
	TestSide(ESide::SecondPlayer, bIsCoop, {Second});
	// In a match alone nobody is the second player.
	TestSide(ESide::SecondPlayer, not bIsCoop, {});
	TestSide(ESide::Enemy, not bIsCoop, {Enemy});
	TestSide(ESide::Enemy, bIsCoop, {Enemy});
	TestSide(ESide::Everybody, not bIsCoop, {First, Enemy});
	TestSide(ESide::Everybody, bIsCoop, {First, Second, Enemy});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderHappenedUnitsTest, "RTS.WorldBuilder.HappenedUnits", WorldBuilderHappenedTestsPrivate::Flags)

bool FWorldBuilderHappenedUnitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderHappenedTestsPrivate;
	const FWorldBuilderMission Mission = MakeMission();
	UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>();
	FWorldBuilderUnitEntry& Entry = Catalog->Units.AddDefaulted_GetRef();
	Entry.Id = TEXT("TestTank");
	const FWorldBuilderHappenedRules Rules(Mission, Catalog, false, Enemy);
	for (const EKind Kind : {EKind::AnyLost, EKind::AnyAttacked, EKind::AnyEnters, EKind::AnyLeaves})
	{
		FWorldBuilderHappened Happened = MakeHappened(Kind, First);
		Happened.Seen = MakeTank(First);
		Happened.Seen.Option = Entry.Unit.ToTrainingOption();
		Happened.RegionKey = RegionKey;
		FWorldBuilderStatement Event = MakeEvent(Kind);
		Event.PointKey = RegionKey;
		Event.Place = FWorldBuilderPlace();
		const auto TestMeant = [&](const TCHAR* const What, const bool bExpected, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
		{
			FWorldBuilderStatement Changed = Event;
			Change(Changed);
			TestEqual(FString::Printf(TEXT("%s, kind %d"), What, static_cast<int32>(Kind)), Rules.GetIsMeant(Changed, Happened), bExpected);
		};
		const bool bCrosses = Kind == EKind::AnyEnters || Kind == EKind::AnyLeaves;
		TestMeant(TEXT("Any unit"), true, [](FWorldBuilderStatement&) {});
		TestMeant(TEXT("Another event"), false, [](FWorldBuilderStatement& Line) { Line.Kind = EKind::UnitTrained; });
		TestMeant(TEXT("Its type"), true, [](FWorldBuilderStatement& Line) { Line.Place.Type = EType::Tanks; });
		TestMeant(TEXT("Another type"), false, [](FWorldBuilderStatement& Line) { Line.Place.Type = EType::Infantry; });
		TestMeant(TEXT("The other side"), false, [](FWorldBuilderStatement& Line) { Line.Place.Side = ESide::Enemy; });
		TestMeant(TEXT("The one unit"), true, [&Entry](FWorldBuilderStatement& Line)
		{
			Line.Place.Type = EType::OneUnit;
			Line.Place.UnitId = Entry.Id;
		});
		TestMeant(TEXT("A unit that the game no longer has"), false, [](FWorldBuilderStatement& Line)
		{
			Line.Place.Type = EType::OneUnit;
			Line.Place.UnitId = TEXT("Unknown");
		});
		TestMeant(TEXT("In its region"), true, [](FWorldBuilderStatement& Line) { Line.Place.RegionKey = RegionKey; });
		TestMeant(TEXT("In another region"), false, [](FWorldBuilderStatement& Line) { Line.Place.RegionKey = OtherRegionKey; });
		TestMeant(TEXT("In a region that is gone"), false, [](FWorldBuilderStatement& Line) { Line.Place.RegionKey = OtherRegionKey + 1; });
		TestMeant(TEXT("Crosses another region"), not bCrosses, [](FWorldBuilderStatement& Line) { Line.PointKey = OtherRegionKey; });
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderHappenedStagesTest, "RTS.WorldBuilder.HappenedStages", WorldBuilderHappenedTestsPrivate::Flags)

bool FWorldBuilderHappenedStagesTest::RunTest(const FString&)
{
	using namespace WorldBuilderHappenedTestsPrivate;
	const FWorldBuilderMission Mission = MakeMission();
	const FWorldBuilderHappenedRules Rules(Mission, nullptr, false, Enemy);
	for (const EKind Kind : {EKind::BuildingBuilt, EKind::UnitTrained, EKind::TechResearched, EKind::Scavenged})
	{
		for (const EStage Asked : Stages)
		{
			for (const EStage Came : Stages)
			{
				FWorldBuilderStatement Event = MakeEvent(Kind, Asked);
				Event.Place = FWorldBuilderPlace();
				TestEqual(FString::Printf(TEXT("Kind %d asks %d, was %d"), static_cast<int32>(Kind), static_cast<int32>(Asked),
				                          static_cast<int32>(Came)),
				          Rules.GetIsMeant(Event, MakeHappened(Kind, First, Came)), Asked == Came);
				TestFalse(TEXT("What the enemy does is not what the players do"), Rules.GetIsMeant(Event, MakeHappened(Kind, Enemy, Came)));
			}
		}
	}
	FWorldBuilderHappened Research = MakeHappened(EKind::TechResearched, First);
	Research.Technology = ETechnology::Tech_LightCalibreApcr;
	FWorldBuilderStatement Event = MakeEvent(EKind::TechResearched);
	Event.Technology = ETechnology::Tech_NONE;
	TestTrue(TEXT("Any technology"), Rules.GetIsMeant(Event, Research));
	Event.Technology = ETechnology::Tech_LightCalibreApcr;
	TestTrue(TEXT("This technology"), Rules.GetIsMeant(Event, Research));
	Research.Technology = ETechnology::Tech_NONE;
	TestFalse(TEXT("Another technology"), Rules.GetIsMeant(Event, Research));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderHappenedBuiltTest, "RTS.WorldBuilder.HappenedBuilt", WorldBuilderHappenedTestsPrivate::Flags)

bool FWorldBuilderHappenedBuiltTest::RunTest(const FString&)
{
	using namespace WorldBuilderHappenedTestsPrivate;
	const FWorldBuilderMission Mission = MakeMission();
	const FWorldBuilderHappenedRules Rules(Mission, nullptr, false, Enemy);
	const auto GetCounts = [&Rules](const EBuilt Asked, const FTrainingOption& Built, const bool bIsFieldDefense)
	{
		FWorldBuilderStatement Event = MakeEvent(EKind::BuildingBuilt);
		Event.BuiltKind = Asked;
		FWorldBuilderHappened Happened = MakeHappened(EKind::BuildingBuilt, First);
		Happened.Seen.Option = Built;
		Happened.bIsFieldDefense = bIsFieldDefense;
		return Rules.GetIsMeant(Event, Happened);
	};
	constexpr bool bIsFieldDefense = true;
	const FTrainingOption Expansion;
	TestTrue(TEXT("Any expansion"), GetCounts(EBuilt::Any, Expansion, not bIsFieldDefense));
	TestTrue(TEXT("An expansion"), GetCounts(EBuilt::Expansion, Expansion, not bIsFieldDefense));
	TestFalse(TEXT("A field defense is no expansion"), GetCounts(EBuilt::Expansion, Expansion, bIsFieldDefense));
	TestTrue(TEXT("A field defense"), GetCounts(EBuilt::FieldDefense, Expansion, bIsFieldDefense));
	TestFalse(TEXT("An expansion is no field defense"), GetCounts(EBuilt::FieldDefense, Expansion, not bIsFieldDefense));
	TestFalse(TEXT("An expansion is no building of the base"), GetCounts(EBuilt::BaseBuilding, Expansion, not bIsFieldDefense));
	constexpr int32 Buildings = static_cast<int32>(EWorldBuilderBuilding::Count);
	for (int32 Built = 0; Built < Buildings; ++Built)
	{
		const FTrainingOption Option = MakeBuilding(static_cast<EWorldBuilderBuilding>(Built));
		TestTrue(TEXT("Any building"), GetCounts(EBuilt::Any, Option, not bIsFieldDefense));
		TestTrue(TEXT("A building of the base"), GetCounts(EBuilt::BaseBuilding, Option, not bIsFieldDefense));
		TestFalse(TEXT("No expansion"), GetCounts(EBuilt::Expansion, Option, not bIsFieldDefense));
		for (int32 Asked = 0; Asked < Buildings; ++Asked)
		{
			const EBuilt Kind = static_cast<EBuilt>(static_cast<int32>(EBuilt::FirstBuilding) + Asked);
			TestEqual(FString::Printf(TEXT("Asks for building %d, built %d"), Asked, Built),
			          GetCounts(Kind, Option, not bIsFieldDefense), Asked == Built);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderHappenedStrikeTest, "RTS.WorldBuilder.HappenedStrikes", WorldBuilderHappenedTestsPrivate::Flags)

bool FWorldBuilderHappenedStrikeTest::RunTest(const FString&)
{
	using namespace WorldBuilderHappenedTestsPrivate;
	const FWorldBuilderMission Mission = MakeMission();
	const FWorldBuilderHappenedRules Rules(Mission, nullptr, false, Enemy);
	FWorldBuilderStatement Event = MakeEvent(EKind::StrikeCalled);
	FWorldBuilderHappened Called = MakeHappened(EKind::StrikeCalled, First);
	for (int32 Strike = 0; Strike < static_cast<int32>(EWorldBuilderStrike::Count); ++Strike)
	{
		for (const bool bIsSoviet : {false, true})
		{
			Called.Ability = WorldBuilderStrikeAbilities::Get(static_cast<EWorldBuilderStrike>(Strike), bIsSoviet);
			Event.CalledStrike = 0;
			TestTrue(TEXT("Any strike"), Rules.GetIsMeant(Event, Called));
			Event.CalledStrike = static_cast<uint8>(Strike + 1);
			const bool bHasOne = Called.Ability != EGlobalAbility::GA_None;
			TestEqual(FString::Printf(TEXT("Strike %d, Soviet %d"), Strike, bIsSoviet), Rules.GetIsMeant(Event, Called), bHasOne);
			Called.Ability = EGlobalAbility::GA_None;
			TestFalse(TEXT("Something that is no strike of the list"), Rules.GetIsMeant(Event, Called));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRegionWatchTest, "RTS.WorldBuilder.RegionWatch", WorldBuilderHappenedTestsPrivate::Flags)

bool FWorldBuilderRegionWatchTest::RunTest(const FString&)
{
	using namespace WorldBuilderHappenedTestsPrivate;
	using FUnits = TArray<TPair<FObjectKey, FVector2D>>;
	const FWorldBuilderMission Mission = MakeMission();
	// Any two objects will do for units.
	const FObjectKey Guard(NewObject<UWorldBuilderCatalog>());
	const FObjectKey Visitor(NewObject<UWorldBuilderCatalog>());
	const FVector2D Inside = FVector2D::ZeroVector;
	const FVector2D Between = Outside / 2.0;
	FWorldBuilderRegionWatch Watch;
	TestTrue(TEXT("Nothing to watch"), Watch.GetIsEmpty());
	Watch.Watch(RegionKey);
	Watch.Watch(OtherRegionKey);
	TestTrue(TEXT("Who stands there at the start does not enter"), Watch.Look(Mission, FUnits{{Guard, Inside}, {Visitor, Between}}).IsEmpty());
	TArray<FWorldBuilderRegionWatch::FCrossing> Crossings = Watch.Look(Mission, {{Guard, Inside}, {Visitor, Inside}});
	const auto TestOne = [&](const TCHAR* const What, const FObjectKey& Unit, const int32 Region, const bool bEnters)
	{
		const bool bIsRight = Crossings.Num() == 1 && Crossings[0].Unit == Unit && Crossings[0].RegionKey == Region
			&& Crossings[0].bEnters == bEnters;
		TestTrue(What, bIsRight);
	};
	TestOne(TEXT("One comes in"), Visitor, RegionKey, true);
	TestTrue(TEXT("Only once"), Watch.Look(Mission, FUnits{{Guard, Inside}, {Visitor, Inside}}).IsEmpty());
	Crossings = Watch.Look(Mission, {{Guard, Between}, {Visitor, Inside}});
	TestOne(TEXT("One leaves"), Guard, RegionKey, false);
	Crossings = Watch.Look(Mission, {{Guard, Outside}, {Visitor, Inside}});
	TestOne(TEXT("Into the other region"), Guard, OtherRegionKey, true);
	Crossings = Watch.Look(Mission, {{Guard, Inside}, {Visitor, Inside}});
	TestEqual(TEXT("From one straight into the other"), Crossings.Num(), 2);
	Crossings = Watch.Look(Mission, {{Guard, Inside}});
	TestOne(TEXT("One is not on the map any more"), Visitor, RegionKey, false);
	Crossings = Watch.Look(Mission, {{Guard, Inside}, {Visitor, Inside}});
	TestOne(TEXT("Made in the region during the match"), Visitor, RegionKey, true);
	const FObjectKey Gunner(NewObject<UWorldBuilderCatalog>());
	Watch.Replace(Visitor, Gunner);
	TestTrue(TEXT("A squad that mans a gun goes on as another actor, and has not moved"),
	         Watch.Look(Mission, FUnits{{Guard, Inside}, {Gunner, Inside}}).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderParachuteTest, "RTS.WorldBuilder.Parachutes", WorldBuilderHappenedTestsPrivate::Flags)

bool FWorldBuilderParachuteTest::RunTest(const FString&)
{
	ASquadUnit* const Soldier = NewObject<ASquadUnit>();
	TestFalse(TEXT("Nobody"), WorldBuilderUnitRules::GetIsOnMap(nullptr));
	TestTrue(TEXT("Stands on the map"), WorldBuilderUnitRules::GetIsOnMap(Soldier));
	Soldier->BeginParachuteDrop();
	TestFalse(TEXT("Waits for the plane or hangs under a parachute"), WorldBuilderUnitRules::GetIsOnMap(Soldier));
	Soldier->EndParachuteDrop();
	TestTrue(TEXT("Is down"), WorldBuilderUnitRules::GetIsOnMap(Soldier));
	return true;
}

#endif
