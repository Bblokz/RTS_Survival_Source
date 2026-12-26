// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on lights and fog that stand on the line of a mirror, and on a click at regions that lie in each other.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"

namespace WorldBuilderAttack26MapPrivate
{
	using EWay = EWorldBuilderMirrorWay;
	using ESide = EWorldBuilderMirrorSide;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double CloseCm = 20.0;
	constexpr float SomeYaw = 30.f;
	const FVector2D Middle = FVector2D::ZeroVector;
	// On the line between north and south.
	const FVector2D OnLine(0.0, -3000.0);

	const auto GetNoOffset = [](const FName) { return FVector2D::ZeroVector; };

	struct FCase
	{
		const TCHAR* Name;
		EWay Way;
		ESide Side;
		FVector2D Place;
	};

	const FCase Cases[] = {
		{TEXT("half of the map turned, in the middle"), EWay::Turn, ESide::South, Middle},
		{TEXT("half of the map flipped, on the line"), EWay::Flip, ESide::South, OnLine},
		{TEXT("a quarter turned, in the middle"), EWay::TurnFour, ESide::SouthWest, Middle},
		{TEXT("a quarter flipped, in the middle"), EWay::FlipFour, ESide::SouthWest, Middle},
		{TEXT("a quarter flipped, on a line"), EWay::FlipFour, ESide::SouthWest, OnLine}
	};

	FWorldBuilderMirrorOptions MakeOptions(const FCase& Case)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Mission);
		Options.Way = Case.Way;
		Options.Side = Case.Side;
		return Options;
	}

	void MakeSmall(FWorldBuilderDocument& Document)
	{
		Document.Header.Type = EWorldBuilderMapType::Mission;
		Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
	}

	void AddLamp(FWorldBuilderDocument& Document, const FVector2D& Place, const EWorldBuilderLampKind Kind)
	{
		FWorldBuilderLamp& Lamp = Document.Lamps.AddDefaulted_GetRef();
		Lamp.Key = Document.TakeKey();
		Lamp.Position = Place;
		Lamp.Yaw = SomeYaw;
		Lamp.Look = WorldBuilderLamps::MakeLook(Kind);
	}

	void AddLongFog(FWorldBuilderDocument& Document, const FVector2D& Place)
	{
		const FVector2D LongAndNarrow(8000.0, 2000.0);
		FWorldBuilderFog& Square = Document.Fog.AddDefaulted_GetRef();
		Square.Key = Document.TakeKey();
		Square.Position = Place;
		Square.Yaw = SomeYaw;
		Square.SizeCm = LongAndNarrow;
	}

	void MirrorOnce(const FCase& Case, FWorldBuilderDocument& Document)
	{
		FWorldBuilderEdit Edit;
		WorldBuilderMirror::MirrorContent(MakeOptions(Case), GetNoOffset, Document, Edit);
	}

	/** Checks that each place that belongs to the case has one thing, and the map no others. */
	template <typename ElementType>
	void TestOneEach(FAutomationTestBase& Test, const TCHAR* const What, const FCase& Case, const TArray<ElementType>& Things)
	{
		TArray<FVector2D> Places;
		for (const FWorldBuilderMirrorMap& Map : WorldBuilderMirror::GetMaps(MakeOptions(Case)))
		{
			const FVector2D Place = Map.Apply(Case.Place);
			const bool bIsKnown = Places.ContainsByPredicate([&Place](const FVector2D& Each) { return Each.Equals(Place, CloseCm); });
			if (bIsKnown)
			{
				continue;
			}
			Places.Add(Place);
			const int32 Here = Things.FilterByPredicate([&Place](const ElementType& Each) { return Each.Position.Equals(Place, CloseCm); }).Num();
			Test.TestEqual(FString::Printf(TEXT("%s, %s: how many lie at %s"), What, Case.Name, *Place.ToString()), Here, 1);
		}
		Test.TestEqual(FString::Printf(TEXT("%s, %s: how many the map has"), What, Case.Name), Things.Num(), Places.Num());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26LampTest, "RTS.WorldBuilder.Attack26.MirrorASearchlightOnTheLine",
	WorldBuilderAttack26MapPrivate::Flags)

/**
 * The player puts one searchlight in the middle of the map, or on the line of the mirror, and presses "Mirror once". A house there stays one
 * house. The light gets a second one in the same place that shines the other way, and up to three more when a quarter is copied.
 */
bool FWorldBuilderAttack26LampTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26MapPrivate;
	for (const FCase& Case : Cases)
	{
		FWorldBuilderDocument Round;
		MakeSmall(Round);
		AddLamp(Round, Case.Place, EWorldBuilderLampKind::CampFire);
		MirrorOnce(Case, Round);
		TestOneEach(*this, TEXT("Camp fire"), Case, Round.Lamps);

		FWorldBuilderDocument Aimed;
		MakeSmall(Aimed);
		AddLamp(Aimed, Case.Place, EWorldBuilderLampKind::Searchlight);
		MirrorOnce(Case, Aimed);
		TestOneEach(*this, TEXT("Searchlight"), Case, Aimed.Lamps);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26FogTest, "RTS.WorldBuilder.Attack26.MirrorLongFogOnTheLine",
	WorldBuilderAttack26MapPrivate::Flags)

/**
 * A long narrow bank of fog lies slanting over the middle of the map or over the mirror line. "Mirror once" lays a second bank across it, so
 * the fog there is twice as thick and costs twice as much. The map may have 40 squares at most.
 */
bool FWorldBuilderAttack26FogTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26MapPrivate;
	for (const FCase& Case : Cases)
	{
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		AddLongFog(Document, Case.Place);
		MirrorOnce(Case, Document);
		TestOneEach(*this, TEXT("Long fog"), Case, Document.Fog);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26BothTest, "RTS.WorldBuilder.Attack26.MirrorOnceAfterMirrorWhileYouWork",
	WorldBuilderAttack26MapPrivate::Flags)

/**
 * The player builds with mirroring on and places a searchlight and a bank of fog on the line. Each stays the only one there. To be sure the
 * player also presses "Mirror once" with the same way and side: on a map that is already mirrored that has to add nothing.
 */
bool FWorldBuilderAttack26BothTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26MapPrivate;
	for (const FCase& Case : Cases)
	{
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		FWorldBuilderEdit Placed;
		Placed.LampsBefore = Document.Lamps;
		Placed.FogBefore = Document.Fog;
		AddLamp(Document, Case.Place, EWorldBuilderLampKind::Searchlight);
		AddLongFog(Document, Case.Place);
		Placed.LampsAfter = Document.Lamps;
		Placed.FogAfter = Document.Fog;
		FWorldBuilderEdit Followed;
		(void)WorldBuilderAutoMirror::CopyContent(MakeOptions(Case), GetNoOffset, Placed, Document, Followed);
		TestOneEach(*this, TEXT("Searchlight placed while mirroring is on"), Case, Document.Lamps);
		TestOneEach(*this, TEXT("Fog placed while mirroring is on"), Case, Document.Fog);
		const int32 Lamps = Document.Lamps.Num();
		const int32 Fog = Document.Fog.Num();
		MirrorOnce(Case, Document);
		TestEqual(FString::Printf(TEXT("%s: lights after \"Mirror once\" on the mirrored map"), Case.Name), Document.Lamps.Num(), Lamps);
		TestEqual(FString::Printf(TEXT("%s: squares of fog after \"Mirror once\" on the mirrored map"), Case.Name), Document.Fog.Num(), Fog);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26RegionTest, "RTS.WorldBuilder.Attack26.ClickTheSmallRegionForAnObjective",
	WorldBuilderAttack26MapPrivate::Flags)

/**
 * "Reach the bridge": the region of the bridge lies in the region of the town. "Click a region: choose it", says the bar, and for a trigger a
 * click on the bridge takes the bridge. For an objective it takes the town when that was made first; a click can never choose the bridge.
 */
bool FWorldBuilderAttack26RegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26MapPrivate;
	constexpr double TownCm = 8000.0;
	constexpr double BridgeCm = 1000.0;
	const FVector2D InTown(5000.0, 0.0);
	for (const bool bIsTownFirst : {false, true})
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		const auto AddRegion = [&Map](const TCHAR* const Name, const double Radius)
		{
			FWorldBuilderPoint& Region = Map->Mission.Points.AddDefaulted_GetRef();
			Region.Key = Map->TakeKey();
			Region.Name = Name;
			Region.Shape = EWorldBuilderRegionShape::Circle;
			Region.HalfSize = FVector2D(Radius, Radius);
			return Region.Key;
		};
		const int32 Other = bIsTownFirst ? AddRegion(TEXT("Town"), TownCm) : INDEX_NONE;
		const int32 Bridge = AddRegion(TEXT("Bridge"), BridgeCm);
		const int32 Town = bIsTownFirst ? Other : AddRegion(TEXT("Town"), TownCm);
		Map->Mission.Objectives.AddDefaulted_GetRef().Kind = EWorldBuilderObjectiveKind::Reach;

		const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderMissionEditor Editor;
		Editor.Begin(*Map, *Catalog, [](FWorldBuilderEdit&&) {});
		Editor.SelectObjective(0);
		const TCHAR* const Order = bIsTownFirst ? TEXT("town made first") : TEXT("bridge made first");
		Editor.PressObjective(InTown, nullptr);
		TestEqual(FString::Printf(TEXT("%s: region after a click in the town, beside the bridge"), Order),
		          Map->Mission.Objectives[0].PointKey, Town);
		Editor.PressObjective(Middle, nullptr);
		TestEqual(FString::Printf(TEXT("%s: region after a click on the bridge (the town is %d)"), Order, Town),
		          Map->Mission.Objectives[0].PointKey, Bridge);
	}
	return true;
}

#endif
