// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the road tool: its limits after undo, ends that are dragged onto each other, and long random work.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRoad.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderRoadEditor.h"

namespace WorldBuilderAttack8RoadsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FName LandscapeId(TEXT("WBAttack8_Land"));
	// Shorter than this, nobody sees a road between its two points or can click on it.
	constexpr double LeastRoadCm = 150.0;

	/** The road tool with a map and its undo history, put together as the editor does it. */
	struct FRoadMap
	{
		TSharedRef<FWorldBuilderDocument> Document;
		FWorldBuilderHistory History;
		FWorldBuilderRoadEditor Roads;

		FRoadMap()
			: Document(FWorldBuilderDocument::MakeNew(TEXT("WBAttack8_Roads"), LandscapeId, WorldBuilderLimits::SmallMapComponents))
		{
			Roads.Begin(*Document, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); }, [] {});
		}

		FRoadMap(const FRoadMap&) = delete;
		FRoadMap& operator=(const FRoadMap&) = delete;

		void Click(const FVector2D& Place, const bool bStartsNew = false)
		{
			Roads.Press(Place, bStartsNew);
			Roads.Release();
		}

		void Drag(const FVector2D& From, const FVector2D& To)
		{
			Roads.Press(From, false);
			Roads.Hold(To);
			Roads.Release();
		}

		/** @return False when there was nothing to undo. */
		bool Undo()
		{
			Roads.FinishEdit();
			const bool bHasUndone = History.Undo(*Document, Document->Terrain) != nullptr;
			Roads.CheckSelection();
			return bHasUndone;
		}

		void Redo()
		{
			Roads.FinishEdit();
			(void)History.Redo(*Document, Document->Terrain);
			Roads.CheckSelection();
		}
	};

	bool GetIsFolded(const FWorldBuilderRoad& Road)
	{
		return Road.Points.Num() < 2
			|| (Road.Points.Num() == 2 && FVector2D::Distance(Road.Points[0], Road.Points[1]) < LeastRoadCm);
	}

	/** @return What is wrong with the roads of a map; empty when all is well. */
	FString FindProblem(const FWorldBuilderDocument& Document)
	{
		// A road that runs along the edge can bow a little over it.
		constexpr double BowCm = 1000.0;
		const double Half = Document.Header.GetHalfExtentCm() + BowCm;
		if (Document.Roads.Num() > WorldBuilderRoadLimits::MaxRoads)
		{
			return FString::Printf(TEXT("%d roads"), Document.Roads.Num());
		}
		for (const FWorldBuilderRoad& Road : Document.Roads)
		{
			const bool bIsOutside = Road.Points.ContainsByPredicate([Half](const FVector2D& Point)
			{
				return Point.ContainsNaN() || Point.GetAbsMax() > Half;
			});
			const bool bIsTooWide = Road.WidthCm < WorldBuilderRoadLimits::MinWidthCm || Road.WidthCm > WorldBuilderRoadLimits::MaxWidthCm;
			if (GetIsFolded(Road) || bIsOutside || bIsTooWide || Road.Points.Num() > WorldBuilderRoadLimits::MaxPoints)
			{
				return FString::Printf(TEXT("road %d: %d points, folded %d, outside %d, width %.0f"), Road.Key, Road.Points.Num(),
				                       GetIsFolded(Road), bIsOutside, Road.WidthCm);
			}
		}
		return FString();
	}

	/** @return Whether a saved map gives the same roads when it is opened. */
	bool GetSurvivesSaving(const FWorldBuilderDocument& Document)
	{
		constexpr double ToleranceCm = 1.0;
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Document.ToBytes(), Error);
		if (not Opened.IsValid() || Opened->Roads.Num() != Document.Roads.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Document.Roads.Num(); ++Index)
		{
			const TArray<FVector2D>& Before = Document.Roads[Index].Points;
			const TArray<FVector2D>& After = Opened->Roads[Index].Points;
			for (int32 Point = 0; Point < Before.Num(); ++Point)
			{
				if (not After.IsValidIndex(Point) || not After[Point].Equals(Before[Point], ToleranceCm))
				{
					return false;
				}
			}
		}
		return true;
	}

	/** Does one thing that a player can do with the road tool. */
	void DoSomething(FRoadMap& Map, const FRandomStream& Random)
	{
		// A small part of the map, so roads cross and points are hit; a little over the edge as well.
		const double Half = Map.Document->Header.GetHalfExtentCm();
		const auto MakePlace = [&Random, Half]
		{
			constexpr double ReachCm = 4000.0;
			return FVector2D(Half - ReachCm + Random.FRandRange(0.f, 5000.f), Random.FRandRange(-4000.f, 4000.f));
		};
		constexpr int32 LastWay = 15;
		switch (Random.RandRange(0, LastWay))
		{
		case 0: Map.Roads.DeleteSelected(); break;
		case 1: Map.Roads.DeleteRoad(); break;
		case 2: Map.Roads.Cancel(); break;
		case 3: Map.Roads.SetKind(static_cast<EWorldBuilderRoadKind>(
			Random.RandRange(0, static_cast<int32>(EWorldBuilderRoadKind::Count) - 1))); break;
		case 4: Map.Roads.SetWidth(Random.FRandRange(0.f, 3000.f), true); break;
		case 5: Map.Undo(); break;
		case 6: Map.Redo(); break;
		case 7: Map.Click(MakePlace(), true); break;
		case 8:
		case 9:
		case 10: Map.Drag(MakePlace(), MakePlace()); break;
		default: Map.Click(MakePlace()); break;
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8OneRoadTooManyTest, "RTS.WorldBuilder.Attack8.OneRoadTooMany",
	WorldBuilderAttack8RoadsPrivate::Flags)

/**
 * The map has 60 roads, the most it can have. The player deletes one, clicks the beginning of a new road, thinks better of
 * the deletion and presses Ctrl + Z, and then clicks the end of the new road. That is road 61, and a file with 61 roads is
 * "damaged": the map is saved, but it can never be opened again.
 */
bool FWorldBuilderAttack8OneRoadTooManyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8RoadsPrivate;
	constexpr double FirstRoadY = -18000.0;
	constexpr double RoadStepCm = 600.0;
	constexpr double OpenGroundX = 5000.0;
	constexpr float NarrowCm = 300.f;
	FRoadMap Map;
	for (int32 Index = 0; Index < WorldBuilderRoadLimits::MaxRoads; ++Index)
	{
		FWorldBuilderRoad Road;
		Road.Key = Map.Document->TakeKey();
		Road.WidthCm = NarrowCm;
		const double Y = FirstRoadY + Index * RoadStepCm;
		Road.Points = {FVector2D(-20000.0, Y), FVector2D(-10000.0, Y)};
		Map.Document->Roads.Add(Road);
	}
	Map.Click(FVector2D(-15000.0, FirstRoadY));
	Map.Roads.DeleteRoad();
	TestEqual(TEXT("One road was deleted"), Map.Document->Roads.Num(), WorldBuilderRoadLimits::MaxRoads - 1);
	Map.Click(FVector2D(OpenGroundX, 0.0));
	TestTrue(TEXT("The deletion is undone"), Map.Undo());
	Map.Click(FVector2D(OpenGroundX * 2.0, 0.0));
	TestTrue(FString::Printf(TEXT("A map has at most %d roads, this one has %d"), WorldBuilderRoadLimits::MaxRoads,
	                         Map.Document->Roads.Num()), Map.Document->Roads.Num() <= WorldBuilderRoadLimits::MaxRoads);
	TestTrue(TEXT("The saved map can be opened again with all its roads"), GetSurvivesSaving(*Map.Document));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8FoldedRoadTest, "RTS.WorldBuilder.Attack8.FoldedRoad",
	WorldBuilderAttack8RoadsPrivate::Flags)

/**
 * The player drags the end of a road back onto its beginning. Letting go there puts the road back, because nobody could see
 * a road without length. But a right click, Esc or Ctrl + S while the button is still held ends the change before that: the
 * road without length stays on the map, takes one of the 60 places and nobody finds it.
 */
bool FWorldBuilderAttack8FoldedRoadTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8RoadsPrivate;
	const FVector2D Start = FVector2D::ZeroVector;
	const FVector2D End(3000.0, 0.0);
	const FVector2D OnTheStart(20.0, 0.0);
	enum class EWay : uint8 { Release, RightClick, Save };
	const TPair<EWay, const TCHAR*> Ways[] = {
		{EWay::Release, TEXT("let go")}, {EWay::RightClick, TEXT("right click")}, {EWay::Save, TEXT("Ctrl + S")}
	};
	for (const TPair<EWay, const TCHAR*>& Way : Ways)
	{
		FRoadMap Map;
		Map.Click(Start);
		Map.Click(End);
		TestEqual(TEXT("There is a road"), Map.Document->Roads.Num(), 1);
		Map.Roads.Press(End, false);
		Map.Roads.Hold(OnTheStart);
		if (Way.Key == EWay::RightClick)
		{
			Map.Roads.Cancel();
		}
		if (Way.Key == EWay::Save)
		{
			Map.Roads.FinishEdit();
		}
		// The mouse is still there in the next frame, and then the button goes up.
		Map.Roads.Hold(OnTheStart);
		Map.Roads.Release();
		TestEqual(FString::Printf(TEXT("No road without length is left after: %s"), Way.Value),
		          FindProblem(*Map.Document), FString());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8MergedPointTest, "RTS.WorldBuilder.Attack8.MergedPoint",
	WorldBuilderAttack8RoadsPrivate::Flags)

/**
 * The player drags a point of a road onto its neighbour, so the two become one, and presses Del for the point that is left.
 * The hint says "Del: delete the point". Dragged towards the end of the road that is what happens; dragged towards the
 * beginning nothing is selected any more and Del takes the whole road away.
 */
bool FWorldBuilderAttack8MergedPointTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8RoadsPrivate;
	constexpr double StepCm = 3000.0;
	constexpr int32 Points = 5;
	constexpr double BesideCm = 50.0;
	const auto GetPlace = [](const int32 Point) { return FVector2D(Point * StepCm, 0.0); };
	for (const int32 Direction : {1, -1})
	{
		FRoadMap Map;
		for (int32 Index = 0; Index < Points; ++Index)
		{
			Map.Click(GetPlace(Index));
		}
		constexpr int32 Dragged = 2;
		Map.Drag(GetPlace(Dragged), GetPlace(Dragged + Direction) + FVector2D(BesideCm, 0.0));
		const FWorldBuilderRoad* const Road = Map.Document->Roads.IsEmpty() ? nullptr : &Map.Document->Roads[0];
		TestTrue(TEXT("The two points are one"), Road && Road->Points.Num() == Points - 1);
		Map.Roads.DeleteSelected();
		const FString Way = Direction > 0 ? TEXT("towards the end") : TEXT("towards the beginning");
		TestEqual(TEXT("Roads that are left after Del, with a point dragged ") + Way, Map.Document->Roads.Num(), 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8RoadWorkTest, "RTS.WorldBuilder.Attack8.RandomRoadWork",
	WorldBuilderAttack8RoadsPrivate::Flags)

/**
 * Clicks, drags, deletes, undoes and redoes at random near the edge of the map. Whatever the player does, every road can be
 * seen and stays within the limits, the map opens again after saving, and Ctrl + Z brings back the empty map.
 */
bool FWorldBuilderAttack8RoadWorkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8RoadsPrivate;
	// Fewer than the undo history keeps.
	constexpr int32 Actions = 180;
	for (const int32 Seed : {1941, 1942, 1943, 1944, 1945, 1946})
	{
		const FRandomStream Random(Seed);
		FRoadMap Map;
		for (int32 Action = 0; Action < Actions; ++Action)
		{
			DoSomething(Map, Random);
			const FString Problem = FindProblem(*Map.Document);
			if (not Problem.IsEmpty())
			{
				AddError(FString::Printf(TEXT("seed %d, action %d: %s"), Seed, Action, *Problem));
				return true;
			}
		}
		TestTrue(FString::Printf(TEXT("seed %d: the map opens again with the same roads"), Seed), GetSurvivesSaving(*Map.Document));
		int32 Steps = 0;
		while (Steps <= Actions && Map.Undo())
		{
			++Steps;
		}
		TestEqual(FString::Printf(TEXT("seed %d: roads after undoing all"), Seed), Map.Document->Roads.Num(), 0);
	}
	return true;
}

#endif
