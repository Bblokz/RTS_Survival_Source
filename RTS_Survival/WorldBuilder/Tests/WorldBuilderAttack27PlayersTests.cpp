// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopArrival.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack27PlayersPrivate
{
	using EType = EWorldBuilderMapType;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 OneUnit = 1;
	const FVector2D South(-14000.0, 0.0);
	const FVector2D North(14000.0, 0.0);
	const FName TankId(TEXT("attack27_players_tank"));

	const auto GetNoObjectOffset = [](const FName) { return FVector2D::ZeroVector; };

	TSharedRef<FWorldBuilderDocument> MakeMap(const EType Type, const int32 Size = WorldBuilderLimits::SmallMapComponents)
	{
		const TSharedRef<FWorldBuilderDocument> Document = FWorldBuilderDocument::MakeNew(TEXT("Attack 27"), TEXT("Test"), Size);
		Document->Header.Type = Type;
		return Document;
	}

	FWorldBuilderMirrorOptions MakeFlip(const EType Type)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(Type);
		Options.Way = EWorldBuilderMirrorWay::Flip;
		Options.Side = EWorldBuilderMirrorSide::South;
		Options.bHeights = false;
		Options.bPaint = false;
		Options.bObjects = false;
		Options.bFog = false;
		Options.bLamps = false;
		return Options;
	}

	bool MirrorOnce(FAutomationTestBase& Test, FWorldBuilderDocument& Document, const FWorldBuilderMirrorOptions& Options)
	{
		const FText Problem = WorldBuilderMirror::FindProblem(Document, Options, GetNoObjectOffset);
		if (not Test.TestTrue(TEXT("The chosen parts fit within the limits of Mirror once"), Problem.IsEmpty()))
		{
			return false;
		}
		FWorldBuilderEdit Edit;
		WorldBuilderMirror::MirrorContent(Options, GetNoObjectOffset, Document, Edit);
		return true;
	}

	int32 AddPoint(FWorldBuilderDocument& Document, const FVector2D& Place, const TCHAR* const DisplayName)
	{
		FWorldBuilderPoint& Point = Document.Mission.Points.AddDefaulted_GetRef();
		Point.Key = Document.TakeKey();
		Point.Position = Place;
		Point.Name = DisplayName;
		return Point.Key;
	}

	void AddObject(FWorldBuilderDocument& Document, const FName Id, const FVector2D& Place,
	               const EWorldBuilderOwner Owner = EWorldBuilderOwner::None)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = Id;
		Object.Position = Place;
		Object.Owner = Owner;
		(void)Document.AddObject(Object);
	}

	bool GetHasAdviceAt(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FVector2D& Place)
	{
		constexpr int32 GroundQuads = 4;
		constexpr float TankRadiusCm = 150.f;
		UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>(GetTransientPackage());
		Terrain->GetMutableData().Initialise(FIntPoint(GroundQuads, GroundQuads), {FName(TEXT("Ground"))});
		const auto GetFoot = [](const FName) { return FWorldBuilderFoot(TankRadiusCm); };
		return WorldBuilderValidation::Check(Document, *Terrain, Catalog, GetFoot).ContainsByPredicate([&Place](const FWorldBuilderIssue& Issue)
		{
			return not Issue.bIsError && Issue.Place.IsSet() && Issue.Place.GetValue() == Place;
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27PlayersMinimumRegionEdgeTest,
	"RTS.WorldBuilder.Attack27.PlayersMinimumRegionEdge", WorldBuilderAttack27PlayersPrivate::Flags)

/** The size slider can make a box 3 m from its centre to its edge. The Points tool still promises that the edge can be pulled. */
bool FWorldBuilderAttack27PlayersMinimumRegionEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27PlayersPrivate;
	constexpr double PulledHalfWidthCm = 1200.0;
	constexpr bool bIsFinal = true;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	for (const int32 Size : {WorldBuilderLimits::SmallMapComponents, WorldBuilderLimits::LargeMapComponents})
	{
		const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EType::Mission, Size);
		const double Edge = Document->Header.GetHalfExtentCm() - WorldBuilderMissionLimits::EdgeMarginCm;
		const FVector2D Corner(Edge, Edge);
		const double Minimum = WorldBuilderMissionLimits::MinRegionCm;
		FWorldBuilderMissionEditor Editor;
		Editor.Begin(*Document, *Catalog, [](FWorldBuilderEdit&&) {});
		Editor.SetPlacedShape(EWorldBuilderRegionShape::Box);
		Editor.PressPoint(Corner);
		Editor.ReleasePoint();
		Editor.SetSelectedSize(FVector2D(Minimum), bIsFinal);
		Editor.PressPoint(Corner - FVector2D(Minimum, 0.0));
		Editor.HoldPoint(Corner - FVector2D(PulledHalfWidthCm, 0.0));
		Editor.ReleasePoint();
		const FWorldBuilderPoint* const Region = Editor.GetSelectedPoint();
		const FString Context = FString::Printf(TEXT("At the corner of the %d component map"), Size);
		TestTrue(Context + TEXT(" the edge drag keeps the centre in place"), Region && Region->Position == Corner);
		TestTrue(Context + TEXT(" the edge drag grows only the side being pulled"),
		         Region && Region->HalfSize == FVector2D(PulledHalfWidthCm, Minimum));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27PlayersMirrorKeepsExactStartSlotTest,
	"RTS.WorldBuilder.Attack27.PlayersMirrorKeepsExactStartSlot", WorldBuilderAttack27PlayersPrivate::Flags)

/** A start that already fits the mirror keeps its number and the ownership of the units that are already stationed there. */
bool FWorldBuilderAttack27PlayersMirrorKeepsExactStartSlotTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27PlayersPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EType::Skirmish, WorldBuilderLimits::LargeMapComponents);
	const FVector2D AlongSeam(0.0, 13000.0);
	const FVector2D ExactTwin = North + AlongSeam;
	const FVector2D UnmatchedNorth(28000.0, 0.0);
	constexpr float NorthStartYaw = 180.f;
	constexpr int32 ExactTwinSlot = 2;
	constexpr int32 UnmatchedSlot = 3;
	Document->Header.Starts = {{South}, {South + AlongSeam}, {ExactTwin, NorthStartYaw}, {UnmatchedNorth, NorthStartYaw}};
	const FVector2D Garrison = ExactTwin + FVector2D(0.0, 3000.0);
	AddObject(*Document, TankId, Garrison, EWorldBuilderOwner::Player3);
	if (not MirrorOnce(*this, *Document, MakeFlip(EType::Skirmish)))
	{
		return false;
	}
	const TArray<FWorldBuilderStart>& Starts = Document->Header.Starts;
	TestTrue(TEXT("Start 3 was already the exact twin and stays beside its garrison"),
	         Starts.IsValidIndex(ExactTwinSlot) && Starts[ExactTwinSlot].Position == ExactTwin);
	TestTrue(TEXT("Start 4 moves to the vacant mirrored position"),
	         Starts.IsValidIndex(UnmatchedSlot) && Starts[UnmatchedSlot].Position == North);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27PlayersMirrorRestoresRouteLinkTest,
	"RTS.WorldBuilder.Attack27.PlayersMirrorRestoresRouteLink", WorldBuilderAttack27PlayersPrivate::Flags)

/** A patrol stop can stay at the same spot when its point is cleared. Mirroring the route again should reattach the existing patrol. */
bool FWorldBuilderAttack27PlayersMirrorRestoresRouteLinkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27PlayersPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EType::Mission);
	const FVector2D AlongRoute(0.0, 2400.0);
	const int32 SouthStop = AddPoint(*Document, South + AlongRoute, TEXT("South bridge"));
	const int32 NorthStop = AddPoint(*Document, North + AlongRoute, TEXT("North bridge"));
	FWorldBuilderGroup Patrol;
	Patrol.Type = EWorldBuilderGroupType::Patrol;
	Patrol.Position = South;
	Patrol.Route = {{South}, {South + AlongRoute, SouthStop}};
	Patrol.Units.Add({TankId, OneUnit});
	(void)Document->AddGroup(Patrol);
	FWorldBuilderMirrorOptions Options = MakeFlip(EType::Mission);
	Options.bForces = true;
	constexpr int32 BothPatrols = 2;
	if (not MirrorOnce(*this, *Document, Options)
		|| not TestEqual(TEXT("The first mirror creates one patrol on each side"), Document->Mission.Groups.Num(), BothPatrols))
	{
		return false;
	}
	const FWorldBuilderGroup* const NorthernPatrol = Document->Mission.Groups.FindByPredicate([](const FWorldBuilderGroup& Group)
	{
		return Group.Position == North;
	});
	constexpr int32 LastStop = 1;
	if (not TestTrue(TEXT("The northern patrol initially uses the named northern bridge"),
	                 NorthernPatrol && NorthernPatrol->Route.IsValidIndex(LastStop) && NorthernPatrol->Route[LastStop].PointKey == NorthStop))
	{
		return false;
	}
	const int32 TwinKey = NorthernPatrol->Key;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Document, *Catalog, [](FWorldBuilderEdit&&) {});
	Editor.SelectGroup(TwinKey);
	Editor.SetPlace(LastStop, INDEX_NONE);
	if (not MirrorOnce(*this, *Document, Options))
	{
		return false;
	}
	const FWorldBuilderGroup* const Twin = Document->Mission.FindGroup(TwinKey);
	TestTrue(TEXT("The existing northern patrol again follows the named northern bridge when it moves"),
	         Twin && Twin->Route.IsValidIndex(LastStop) && Twin->Route[LastStop].PointKey == NorthStop);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27PlayersSovietFactionCheckTest,
	"RTS.WorldBuilder.Attack27.PlayersSovietFactionCheck", WorldBuilderAttack27PlayersPrivate::Flags)

/** After a faction change, Check still tells the builder which enemy units are left over from the previous army. */
bool FWorldBuilderAttack27PlayersSovietFactionCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27PlayersPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EType::Mission);
	UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderCatalogEntry& Entry = Catalog->Entries.AddDefaulted_GetRef();
	Entry.Id = TankId;
	Entry.Category = EWorldBuilderCategory::Tanks;
	Entry.Army = EWorldBuilderArmy::German;
	Document->Mission.EnemyAI.Faction = EWorldBuilderEnemyFaction::StrikeDivision;
	const FVector2D TankPlace = FVector2D::ZeroVector;
	AddObject(*Document, TankId, TankPlace, EWorldBuilderOwner::Enemy);
	TestTrue(TEXT("Check gives no advice at the German tank while it fits the enemy army"), not GetHasAdviceAt(*Document, *Catalog, TankPlace));
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Document, *Catalog, [](FWorldBuilderEdit&&) {});
	(void)Editor.SetEnemyFaction(EWorldBuilderEnemyFaction::Soviet);
	TestTrue(TEXT("Check points to the German tank left behind after switching the enemy to Soviets"),
	         GetHasAdviceAt(*Document, *Catalog, TankPlace));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27PlayersSkirmishCrystalSharesTest,
	"RTS.WorldBuilder.Attack27.PlayersSkirmishCrystalShares", WorldBuilderAttack27PlayersPrivate::Flags)

/** With two starts, all harvesters can work even if both of the guest's crystals are a little closer to the host. */
bool FWorldBuilderAttack27PlayersSkirmishCrystalSharesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27PlayersPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EType::Skirmish);
	const FVector2D Host(-8000.0, 0.0);
	const FVector2D Guest(8000.0, 0.0);
	const FVector2D HostOreOffset(0.0, 4000.0);
	const FVector2D SharedOre(-500.0, 0.0);
	const FVector2D SharedOreOffset(0.0, 2000.0);
	Document->Header.Starts = {{Host}, {Guest}};
	const TArray<FVector2D> Crystals = {Host + HostOreOffset, Host - HostOreOffset, SharedOre + SharedOreOffset, SharedOre - SharedOreOffset};
	for (const FVector2D& Crystal : Crystals)
	{
		AddObject(*Document, FName(TEXT("radixite_crystal_large")), Crystal);
	}
	const TArray<int32> Shares = WorldBuilderCoopArrival::ShareCrystals(Crystals, Document->Header.Starts);
	TestTrue(TEXT("The match assigns one crystal to every harvester at the two starts"),
	         Shares.Num() == Crystals.Num() && not Shares.Contains(INDEX_NONE));
	TestTrue(TEXT("Check agrees that the two starts can each supply their two harvesters"), WorldBuilderValidation::GetIsFitForLan(*Document));
	return true;
}

#endif
