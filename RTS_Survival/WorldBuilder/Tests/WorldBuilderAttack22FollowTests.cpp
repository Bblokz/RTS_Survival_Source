// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on mirroring while the player works: things that share one place, where the mirror has to change the right one of them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"

namespace WorldBuilderAttack22FollowPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float CrateCm = 100.f;
	constexpr double CloseCm = 20.0;
	const FName Crate(TEXT("attack22_box"));
	const FVector2D South(-8000.0, 3000.0);
	const FVector2D North(8000.0, 3000.0);

	/** A small mission with mirroring on: the south is flipped to the north. */
	struct FMirroredMap
	{
		FMirroredMap()
		{
			Document.Header.Type = EWorldBuilderMapType::Mission;
			Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
			Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Mission);
			Options.Way = EWorldBuilderMirrorWay::Flip;
			Options.Side = EWorldBuilderMirrorSide::South;
			Options.bForces = true;
		}

		static FWorldBuilderObject MakeCrate(const FVector2D& Place, const float LiftCm)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Crate;
			Object.Position = Place;
			Object.LiftCm = LiftCm;
			return Object;
		}

		/** Places crates in one step of undo, as Paste does. */
		void Place(const TArray<FWorldBuilderObject>& Crates)
		{
			FWorldBuilderEdit Edit;
			for (const FWorldBuilderObject& Each : Crates)
			{
				const int32 Key = Document.AddObject(Each);
				Edit.Objects.Add({TOptional<FWorldBuilderObject>(), *Document.FindObject(Key)});
			}
			Follow(Edit);
		}

		void Delete(const int32 Key)
		{
			FWorldBuilderEdit Edit;
			Edit.Objects.Add({*Document.FindObject(Key), TOptional<FWorldBuilderObject>()});
			Document.RemoveObject(Key);
			Follow(Edit);
		}

		void EditPoints(const TFunctionRef<void(TArray<FWorldBuilderPoint>&)> Change)
		{
			FWorldBuilderEdit Edit;
			Edit.MissionBefore = Document.Mission;
			Change(Document.Mission.Points);
			Document.Mission.FollowPoints();
			Edit.MissionAfter = Document.Mission;
			Follow(Edit);
		}

		void Follow(const FWorldBuilderEdit& Edit)
		{
			FWorldBuilderEdit Copy;
			(void)WorldBuilderAutoMirror::CopyContent(Options, [](const FName) { return FVector2D::ZeroVector; }, Edit, Document, Copy);
		}

		/** @return How high the crates at a place hang, from low to high. */
		FString DescribeStack(const FVector2D& Place) const
		{
			TArray<int32> Lifts;
			for (const FWorldBuilderObject& Object : Document.Objects)
			{
				if (FVector2D::Distance(Object.Position, Place) < CloseCm)
				{
					Lifts.Add(FMath::RoundToInt32(Object.LiftCm));
				}
			}
			Lifts.Sort();
			return FString::JoinBy(Lifts, TEXT(", "), [](const int32 Lift) { return FString::FromInt(Lift); });
		}

		FWorldBuilderDocument Document;
		FWorldBuilderMirrorOptions Options;
	};

	FWorldBuilderPoint MakePoint(const int32 Key, const TCHAR* const Name, const FVector2D& Place, const bool bIsRegion)
	{
		FWorldBuilderPoint Point;
		Point.Key = Key;
		Point.Name = Name;
		Point.Position = Place;
		Point.Shape = bIsRegion ? EWorldBuilderRegionShape::Circle : EWorldBuilderRegionShape::None;
		Point.HalfSize = bIsRegion ? FVector2D(WorldBuilderMissionLimits::NewRegionCm) : FVector2D::ZeroVector;
		return Point;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22BuildStackTest, "RTS.WorldBuilder.Attack22.BuildAStackWithMirrorOn",
	WorldBuilderAttack22FollowPrivate::Flags)

/** "While it is on, what you do is copied to the other sides": also a crate on top of a crate, and a pasted stack. */
bool FWorldBuilderAttack22BuildStackTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22FollowPrivate;
	FMirroredMap Built;
	Built.Place({FMirroredMap::MakeCrate(South, 0.f)});
	Built.Place({FMirroredMap::MakeCrate(South, CrateCm)});
	TestEqual(TEXT("One crate was placed on another: heights of the northern crates"), Built.DescribeStack(North), Built.DescribeStack(South));
	FMirroredMap Pasted;
	Pasted.Place({FMirroredMap::MakeCrate(South, 0.f), FMirroredMap::MakeCrate(South, CrateCm), FMirroredMap::MakeCrate(South, CrateCm * 2.f)});
	TestEqual(TEXT("A stack was pasted: heights of the northern crates"), Pasted.DescribeStack(North), Pasted.DescribeStack(South));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22BreakStackTest, "RTS.WorldBuilder.Attack22.DeleteFromAStackWithMirrorOn",
	WorldBuilderAttack22FollowPrivate::Flags)

/** Both sides have two crates on top of each other. Deleting the upper or the lower one deletes the same one on the other side. */
bool FWorldBuilderAttack22BreakStackTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22FollowPrivate;
	for (const bool bDeletesUpper : {false, true})
	{
		FMirroredMap Map;
		const int32 Lower = Map.Document.AddObject(FMirroredMap::MakeCrate(South, 0.f));
		const int32 Upper = Map.Document.AddObject(FMirroredMap::MakeCrate(South, CrateCm));
		(void)Map.Document.AddObject(FMirroredMap::MakeCrate(North, 0.f));
		(void)Map.Document.AddObject(FMirroredMap::MakeCrate(North, CrateCm));
		Map.Delete(bDeletesUpper ? Upper : Lower);
		TestEqual(FString::Printf(TEXT("The %s crate of the south was deleted: heights of the northern crates"),
		                          bDeletesUpper ? TEXT("upper") : TEXT("lower")), Map.DescribeStack(North), Map.DescribeStack(South));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22MovePointTest, "RTS.WorldBuilder.Attack22.MoveAPointInARegion",
	WorldBuilderAttack22FollowPrivate::Flags)

/**
 * A point in the middle of a region, both on one crossing of the grid, on both sides. The player moves one of the two in the south;
 * in the north the same one has to follow and the other one has to stay, or triggers and forces there use the wrong place.
 */
bool FWorldBuilderAttack22MovePointTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22FollowPrivate;
	const FVector2D Step(-2000.0, 4000.0);
	const FVector2D NorthStep(2000.0, 4000.0);
	for (const bool bMovesRegion : {false, true})
	{
		FMirroredMap Map;
		const int32 Point = Map.Document.TakeKey();
		const int32 Region = Map.Document.TakeKey();
		const int32 PointTwin = Map.Document.TakeKey();
		const int32 RegionTwin = Map.Document.TakeKey();
		Map.Document.Mission.Points = {
			MakePoint(Point, TEXT("Post"), South, false), MakePoint(Region, TEXT("Yard"), South, true),
			MakePoint(PointTwin, TEXT("Post 2"), North, false), MakePoint(RegionTwin, TEXT("Yard 2"), North, true)
		};
		const int32 Moved = bMovesRegion ? Region : Point;
		Map.EditPoints([Moved, &Step](TArray<FWorldBuilderPoint>& Points)
		{
			Points.FindByPredicate([Moved](const FWorldBuilderPoint& Each) { return Each.Key == Moved; })->Position += Step;
		});
		const FWorldBuilderPoint* const NewPoint = Map.Document.Mission.FindPoint(PointTwin);
		const FWorldBuilderPoint* const NewRegion = Map.Document.Mission.FindPoint(RegionTwin);
		const FString What = bMovesRegion ? TEXT("The southern region was moved: ") : TEXT("The southern point was moved: ");
		if (not TestTrue(What + TEXT("both northern ones are still there"), NewPoint && NewRegion))
		{
			continue;
		}
		TestEqual(What + TEXT("place of the northern point"), NewPoint->Position, bMovesRegion ? North : North + NorthStep);
		TestEqual(What + TEXT("place of the northern region"), NewRegion->Position, bMovesRegion ? North + NorthStep : North);
		TestTrue(What + TEXT("the northern point is still no region, and the region is still one"),
		         not NewPoint->GetIsRegion() && NewRegion->GetIsRegion());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22PlacePointTest, "RTS.WorldBuilder.Attack22.PlaceAPointInARegion",
	WorldBuilderAttack22FollowPrivate::Flags)

/** Both sides have a region. The player places a point in the middle of the southern one, so the northern one has to get one too. */
bool FWorldBuilderAttack22PlacePointTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22FollowPrivate;
	FMirroredMap Map;
	const int32 Region = Map.Document.TakeKey();
	const int32 RegionTwin = Map.Document.TakeKey();
	const int32 Point = Map.Document.TakeKey();
	Map.Document.Mission.Points = {MakePoint(Region, TEXT("Yard"), South, true), MakePoint(RegionTwin, TEXT("Yard 2"), North, true)};
	Map.EditPoints([Point](TArray<FWorldBuilderPoint>& Points) { Points.Add(MakePoint(Point, TEXT("Post"), South, false)); });
	const int32 InNorth = Map.Document.Mission.Points.FilterByPredicate([](const FWorldBuilderPoint& Each)
	{
		return FVector2D::Distance(Each.Position, North) < CloseCm;
	}).Num();
	TestEqual(TEXT("The south has a region with a point in it: points and regions on that place in the north"), InNorth, 2);
	return true;
}

#endif
