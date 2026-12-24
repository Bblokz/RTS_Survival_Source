// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderGizmo.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderRow.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStartOwners.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderFill.h"

namespace WorldBuilderToolTestsPrivate
{
	constexpr float QuadCm = 100.f;
	constexpr int32 Quads = 64;
	constexpr float WallCm = 600.f;

	FWorldBuilderTerrainData MakeFlat()
	{
		FWorldBuilderTerrainData Terrain;
		Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass"), TEXT("Sand")});
		return Terrain;
	}

	/** Raises a square plateau, so a slope runs all around it. */
	void Raise(FWorldBuilderTerrainData& Terrain, const FIntRect& Rect)
	{
		for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
		{
			for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
			{
				Terrain.SetHeight(X, Y, WallCm);
			}
		}
	}

	bool GetHas(const FWorldBuilderFillArea& Area, const int32 X, const int32 Y)
	{
		return Area.Vertices.Contains(Y * (Quads + 1) + X);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderGroundHeightTest, "RTS.WorldBuilder.GroundHeight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderGroundHeightTest::RunTest(const FString&)
{
	using namespace WorldBuilderToolTestsPrivate;
	FWorldBuilderTerrainData Terrain = MakeFlat();
	constexpr int32 At = 10;
	Terrain.SetHeight(At + 1, At, WallCm);
	const auto GetHeight = [&Terrain](const double X, const double Y)
	{
		return Terrain.GetInterpolatedHeight(FVector2D(At + X, At + Y));
	};
	TestEqual(TEXT("On a corner"), GetHeight(1.0, 0.0), WallCm);
	TestEqual(TEXT("Halfway to the corner"), GetHeight(0.5, 0.0), WallCm * 0.5f);
	TestEqual(TEXT("The cut through the quad stays low"), GetHeight(0.5, 0.5), 0.f);
	TestEqual(TEXT("The other triangle is flat"), GetHeight(0.25, 0.75), 0.f);
	TestEqual(TEXT("Inside the raised triangle"), GetHeight(0.75, 0.25), WallCm * 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFillTest, "RTS.WorldBuilder.FillArea",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFillTest::RunTest(const FString&)
{
	using namespace WorldBuilderToolTestsPrivate;
	FWorldBuilderTerrainData Terrain = MakeFlat();
	Raise(Terrain, FIntRect(20, 20, 40, 40));
	const auto Find = [&Terrain](const double X, const double Y)
	{
		return WorldBuilderFill::FindArea(Terrain, FVector2D(X, Y), QuadCm, WorldBuilderFill::DefaultEdgeDegrees);
	};
	const FWorldBuilderFillArea Top = Find(30.0, 30.0);
	TestTrue(TEXT("The top of a plateau is enclosed"), Top.bIsEnclosed);
	TestTrue(TEXT("The top is filled"), GetHas(Top, 30, 30) && GetHas(Top, 22, 22));
	TestFalse(TEXT("The ground around it is not"), GetHas(Top, 10, 30) || GetHas(Top, 17, 30));
	const FWorldBuilderFillArea Outside = Find(5.0, 5.0);
	TestFalse(TEXT("The ground around it is open"), Outside.bIsEnclosed);
	TestTrue(TEXT("The open ground is filled to every corner"), GetHas(Outside, 0, 0) && GetHas(Outside, Quads, Quads)
	         && GetHas(Outside, Quads, 0));
	TestFalse(TEXT("But not the plateau"), GetHas(Outside, 30, 30));
	const FWorldBuilderFillArea Slope = Find(20.0, 30.0);
	TestTrue(TEXT("A click on the slope fills the slope around the plateau"), GetHas(Slope, 20, 30) && GetHas(Slope, 39, 30)
	         && not GetHas(Slope, 30, 30));
	WorldBuilderFill::Paint(Terrain, Top, 1);
	TestTrue(TEXT("The layer covers the area only"), Terrain.GetWeights(1)[30 * (Quads + 1) + 30] == FWorldBuilderTerrainData::FullWeight
	         && Terrain.GetWeights(1)[30 * (Quads + 1) + 5] == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderGizmoTest, "RTS.WorldBuilder.Gizmo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderGizmoTest::RunTest(const FString&)
{
	FWorldBuilderGizmo Gizmo;
	const FVector Eye(0.0, 0.0, 5000.0);
	FWorldBuilderGizmoPose Pose;
	Pose.bCanLift = true;
	Gizmo.Place(Pose, Eye);
	using enum EWorldBuilderGizmoPart;
	const FWorldBuilderGizmoHandle North{Move, EWorldBuilderAxis::North};
	const auto Project = [](const FVector& World, FVector2D& OutScreen)
	{
		OutScreen = FVector2D(World.X, World.Y);
		return true;
	};
	Gizmo.Hover(FVector2D(Gizmo.GetTip(EWorldBuilderAxis::North)) * 0.8, Project);
	TestTrue(TEXT("The arrow under the mouse is found"), Gizmo.GetHovered() == North);
	Gizmo.Hover(FVector2D(-900.0, -900.0), Project);
	TestFalse(TEXT("Beside the arrows there is none"), Gizmo.GetHovered().IsSet());
	Gizmo.Grab(North, Eye, FVector(0.1, 0.0, -1.0));
	const FVector Moved = Gizmo.GetMove(Eye, FVector(0.3, 0.2, -1.0));
	TestTrue(TEXT("It moves along its axis only"), FMath::IsNearlyZero(Moved.Y) && FMath::IsNearlyZero(Moved.Z) && Moved.X > 500.0);
	Gizmo.Grab({Move, EWorldBuilderAxis::Up}, FVector(3000.0, 0.0, 500.0), FVector(-1.0, 0.0, 0.0));
	const FVector Lift = Gizmo.GetMove(FVector(3000.0, 0.0, 800.0), FVector(-1.0, 0.0, 0.0));
	TestTrue(TEXT("The blue arrow lifts"), Lift.Equals(FVector(0.0, 0.0, 300.0), 1.0));
	Gizmo.Place(Pose, FVector(-1700.0, 0.0, 4700.0));
	TestTrue(TEXT("Seen from the south the red arrow is not behind the blue one"), Gizmo.GetTip(EWorldBuilderAxis::North).X < 0.0);
	TestTrue(TEXT("The green one stays"), Gizmo.GetTip(EWorldBuilderAxis::East).Y > 0.0);
	Gizmo.Place(Pose, FVector(1700.0, 0.0, 4700.0));
	TestTrue(TEXT("Seen from the north it points north"), Gizmo.GetTip(EWorldBuilderAxis::North).X > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderGizmoShapeTest, "RTS.WorldBuilder.GizmoShape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderGizmoShapeTest::RunTest(const FString&)
{
	using enum EWorldBuilderGizmoPart;
	const FVector Eye(0.0, 0.0, 5000.0);
	const auto Project = [](const FVector& World, FVector2D& OutScreen)
	{
		OutScreen = FVector2D(World.X, World.Y);
		return true;
	};
	FWorldBuilderGizmo Gizmo;
	FWorldBuilderGizmoPose Pose;
	Gizmo.Place(Pose, Eye);
	TestEqual(TEXT("A start has two arrows and one arc"), Gizmo.GetHandles().Num(), 3);
	TestFalse(TEXT("A start cannot be scaled"), Gizmo.GetHasMode(EWorldBuilderGizmoMode::Scale));
	Pose.bCanLift = Pose.bCanTilt = Pose.bCanStretch = Pose.bCanScale = true;
	Gizmo.Place(Pose, Eye);
	TestEqual(TEXT("An object has everything"), Gizmo.GetHandles().Num(), 10);
	for (const FWorldBuilderGizmoHandle& Handle : Gizmo.GetHandles())
	{
		const bool bIsBlock = Handle.Part == Stretch || Handle.Part == Scale;
		if (bIsBlock && Handle.Axis != EWorldBuilderAxis::Up)
		{
			Gizmo.Hover(FVector2D(Gizmo.GetBlock(Handle)), Project);
			TestTrue(TEXT("Each block can be taken"), Gizmo.GetHovered() == Handle);
		}
	}
	Gizmo.SetMode(EWorldBuilderGizmoMode::Turn);
	TestEqual(TEXT("With R only the arcs show"), Gizmo.GetHandles().Num(), 3);
	Gizmo.SetMode(EWorldBuilderGizmoMode::Scale);
	TestEqual(TEXT("With S only the blocks show"), Gizmo.GetHandles().Num(), 4);
	Gizmo.SetMode(EWorldBuilderGizmoMode::All);

	const FVector Down = FVector::DownVector;
	Gizmo.Grab({Turn, EWorldBuilderAxis::Up}, FVector(1000.0, 0.0, 5000.0), Down);
	TestEqual(TEXT("The arc turns with the mouse"), Gizmo.GetTurnDegrees(FVector(0.0, 1000.0, 5000.0), Down), 90.0, 0.01);
	Gizmo.Grab({Stretch, EWorldBuilderAxis::East}, FVector(0.0, 1000.0, 5000.0), Down);
	TestEqual(TEXT("The block stretches with the mouse"), Gizmo.GetStretch(FVector(0.0, 1500.0, 5000.0), Down), 1.5, 0.01);
	TestTrue(TEXT("To the right and up is larger"), FWorldBuilderGizmo::GetScaleFactor({0.0, 0.0}, {90.0, -90.0}) > 1.9);

	// Pulled along the front of the arc, which is seen from its side here.
	Gizmo.Place(Pose, FVector(5000.0, 0.0, 0.0));
	Gizmo.Grab({Turn, EWorldBuilderAxis::Up}, FVector(5000.0, 0.0, 0.0), FVector(-1.0, 0.0, 0.0));
	TestTrue(TEXT("An arc seen from its side still turns"),
	         Gizmo.GetTurnDegrees(FVector(5000.0, 200.0, 0.0), FVector(-1.0, 0.0, 0.0)) > 5.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRowTest, "RTS.WorldBuilder.Row",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderRowTest::RunTest(const FString&)
{
	constexpr double JoinCm = 6.0;
	constexpr int32 Many = 1000;
	const auto Flat = [](const FVector2D&) { return 0.0; };
	FWorldBuilderRowKind Wall;
	// A wall along its Y side, with the pivot at one end.
	Wall.Foot = FBox2D(FVector2D(-20.0, 0.0), FVector2D(20.0, 400.0));
	Wall.bIsJoined = true;
	TArray<FVector2D> Path = {FVector2D::ZeroVector};
	TestEqual(TEXT("A click places one"), WorldBuilderRows::Lay(Path, Wall, {}, Many, Flat).Num(), 1);

	// A quarter of a circle.
	constexpr double RadiusCm = 4000.0;
	for (int32 Degrees = 1; Degrees <= 90; ++Degrees)
	{
		const double Angle = FMath::DegreesToRadians(static_cast<double>(Degrees));
		WorldBuilderRows::Extend(Path, FVector2D(FMath::Sin(Angle), 1.0 - FMath::Cos(Angle)) * RadiusCm, Wall);
	}
	const TArray<FWorldBuilderRowPiece> Bend = WorldBuilderRows::Lay(Path, Wall, {}, Many, Flat);
	TestTrue(TEXT("The bend is full"), Bend.Num() >= 15 && Bend.Num() <= 17);
	for (int32 Index = 1; Index < Bend.Num(); ++Index)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (const FVector2D& One : WorldBuilderRows::GetEnds(Wall, Bend[Index - 1].Position, Bend[Index - 1].Yaw))
		{
			for (const FVector2D& Other : WorldBuilderRows::GetEnds(Wall, Bend[Index].Position, Bend[Index].Yaw))
			{
				Nearest = FMath::Min(Nearest, FVector2D::Distance(One, Other));
			}
		}
		TestTrue(FString::Printf(TEXT("Wall %d starts where the one before it ends"), Index), Nearest < JoinCm);
	}
	TArray<FVector2D> Longer = Path;
	WorldBuilderRows::Extend(Longer, Path.Last() + FVector2D(0.0, 3000.0), Wall);
	const TArray<FWorldBuilderRowPiece> More = WorldBuilderRows::Lay(Longer, Wall, {}, Many, Flat);
	TestTrue(TEXT("The first walls stay in place"), More.Num() > Bend.Num() && More[5].Position.Equals(Bend[5].Position, 0.01));

	TArray<FVector2D> Back = {FVector2D::ZeroVector};
	WorldBuilderRows::Extend(Back, FVector2D(4000.0, 0.0), Wall);
	WorldBuilderRows::Extend(Back, FVector2D(1000.0, 10.0), Wall);
	TestTrue(TEXT("Going back makes it shorter"), WorldBuilderRows::Lay(Back, Wall, {}, Many, Flat).Num() <= 4);

	Wall.bLeans = true;
	const auto Slope = [](const FVector2D& Place) { return Place.X * 0.5; };
	const TArray<FVector2D> Line = {FVector2D::ZeroVector, FVector2D(3000.0, 0.0)};
	const TArray<FWorldBuilderRowPiece> Uphill = WorldBuilderRows::Lay(Line, Wall, {}, Many, Slope);
	TestTrue(TEXT("Leaning walls meet from the first one on"), FMath::IsNearlyEqual(
		         FVector2D::Distance(Uphill[0].Position, Uphill[1].Position),
		         FVector2D::Distance(Uphill[1].Position, Uphill[2].Position), JoinCm));
	const TArray<FVector2D> Nudge = {FVector2D::ZeroVector, FVector2D(0.0, 30.0)};
	const TArray<FWorldBuilderRowPiece> Near = WorldBuilderRows::Lay(Nudge, Wall, FVector2D(60.0, 0.0), Many, Flat);
	TestTrue(TEXT("A click beside another wall places what the mouse showed"),
	         Near.Num() == 1 && Near[0].Position.IsZero() && Near[0].Yaw == Wall.Yaw);
	TestTrue(TEXT("Walls lean with the slope"), FMath::IsNearlyEqual(FMath::Abs(Uphill[2].Roll), 26.565f, 0.1f));
	const FRotator Turned(Uphill[2].Pitch, Uphill[2].Yaw, Uphill[2].Roll);
	const FVector Along = Turned.RotateVector(FVector::RightVector);
	TestTrue(TEXT("The end uphill is the high one"), Along.X * Along.Z > 0.0);

	FWorldBuilderRowKind Tree;
	Tree.Foot = FBox2D(FVector2D(-200.0), FVector2D(200.0));
	Tree.Yaw = 30.f;
	const TArray<FWorldBuilderRowPiece> Trees = WorldBuilderRows::Lay(Line, Tree, {}, Many, Flat);
	TestTrue(TEXT("Trees keep their turn and their distance"), Trees.Num() > 4 && Trees[3].Yaw == 30.f
	         && FVector2D::Distance(Trees[3].Position, Trees[4].Position) > 390.0);
	TestEqual(TEXT("No more than there is room for"), WorldBuilderRows::Lay(Line, Tree, {}, 3, Flat).Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMirrorPartTest, "RTS.WorldBuilder.MirrorPart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderMirrorPartTest::RunTest(const FString&)
{
	using namespace WorldBuilderToolTestsPrivate;
	const EWorldBuilderMirrorWay Ways[] = {EWorldBuilderMirrorWay::Turn, EWorldBuilderMirrorWay::Flip,
		EWorldBuilderMirrorWay::TurnFour, EWorldBuilderMirrorWay::FlipFour};
	// Away from the seams, and right across the middle.
	const FIntRect Places[] = {FIntRect(8, 40, 14, 45), FIntRect(28, 30, 38, 36)};
	for (const EWorldBuilderMirrorWay Way : Ways)
	{
		for (const FIntRect& Place : Places)
		{
			FWorldBuilderMirrorOptions Options;
			Options.Way = Way;
			Options.Side = EWorldBuilderMirrorSide::SouthWest;
			Options.SeamM = 0.f;
			const FWorldBuilderTerrainData Before = MakeFlat();
			FWorldBuilderTerrainData Terrain = Before;
			Raise(Terrain, Place);
			const FWorldBuilderTerrainData Raised = Terrain;
			FWorldBuilderEdit Edit;
			FWorldBuilderHistory::RecordTerrain(Before, Terrain, Place, Edit);
			WorldBuilderAutoMirror::CopyTerrain(Options, Edit, Terrain);
			FWorldBuilderTerrainData Whole = Terrain;
			WorldBuilderMirror::MirrorTerrain(Options, QuadCm, Whole);
			const FString Name = FString::Printf(TEXT("way %d, place %d"), static_cast<int32>(Way), Place.Min.X);
			TestTrue(TEXT("All sides are the same, ") + Name, Terrain.GetHeights() == Whole.GetHeights());
			int32 Lowered = 0;
			for (int32 Index = 0; Index < Raised.GetHeights().Num(); ++Index)
			{
				Lowered += Terrain.GetHeights()[Index] < Raised.GetHeights()[Index] ? 1 : 0;
			}
			TestEqual(TEXT("Nothing of the stroke is lost, on either side of a seam, ") + Name, Lowered, 0);
		}
	}
	return true;
}

namespace WorldBuilderToolTestsPrivate
{
	/** A small map, mirrored by a half turn: the south against the north. */
	struct FMirrorMap
	{
		FMirrorMap()
		{
			Options.Way = EWorldBuilderMirrorWay::Turn;
			Options.Side = EWorldBuilderMirrorSide::South;
			Document.Header.Type = EWorldBuilderMapType::Skirmish;
		}

		int32 Add(const FName Kind, const FVector2D& Position)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Kind;
			Object.Position = Position;
			return Document.AddObject(Object);
		}

		/** Changes or removes objects as the player does, and lets the mirror follow. */
		FWorldBuilderEdit Do(const TArray<int32>& Keys, const TOptional<FVector2D>& Move)
		{
			FWorldBuilderEdit Edit;
			for (const int32 Key : Keys)
			{
				const FWorldBuilderObject Before = *Document.FindObject(Key);
				FWorldBuilderObject After = Before;
				After.Position += Move.Get(FVector2D::ZeroVector);
				Edit.Objects.Add({Before, Move.IsSet() ? TOptional<FWorldBuilderObject>(After) : TOptional<FWorldBuilderObject>()});
				Document.RemoveObject(Key);
				if (Move.IsSet())
				{
					Document.AddObject(After);
				}
			}
			return Follow(Edit);
		}

		FWorldBuilderEdit Place(const FName Kind, const FVector2D& Position)
		{
			FWorldBuilderEdit Edit;
			const int32 Key = Add(Kind, Position);
			Edit.Objects.Add({TOptional<FWorldBuilderObject>(), *Document.FindObject(Key)});
			return Follow(Edit);
		}

		FWorldBuilderEdit Follow(const FWorldBuilderEdit& Edit)
		{
			FWorldBuilderEdit Copy;
			WorldBuilderAutoMirror::CopyContent(Options, [this](const FName) { return Middle; }, Edit, Document, Copy);
			return Copy;
		}

		bool GetHas(const FName Kind, const FVector2D& Position) const
		{
			return Document.Objects.ContainsByPredicate([&](const FWorldBuilderObject& Object)
			{
				return Object.CatalogId == Kind && Object.Position.Equals(Position, 1.0);
			});
		}

		FWorldBuilderDocument Document;
		FWorldBuilderMirrorOptions Options;
		FVector2D Middle = FVector2D::ZeroVector;
	};

	const FName Tree = TEXT("tree");
	const FName House = TEXT("house");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAutoMirrorTest, "RTS.WorldBuilder.AutoMirror",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAutoMirrorTest::RunTest(const FString&)
{
	using namespace WorldBuilderToolTestsPrivate;
	const FVector2D South(-5000.0, 1000.0);
	{
		// A map that is not the same on both sides: nothing that was not touched may change.
		FMirrorMap Map;
		Map.Add(House, FVector2D(4000.0, -7000.0));
		Map.Place(Tree, South);
		TestTrue(TEXT("The new tree has a twin and the lone house stays"), Map.Document.Objects.Num() == 3
		         && Map.GetHas(Tree, -South) && Map.GetHas(House, FVector2D(4000.0, -7000.0)));
	}
	{
		FMirrorMap Map;
		const FVector2D Other(6000.0, 3000.0);
		const int32 SouthTree = Map.Add(Tree, South);
		Map.Add(Tree, -South);
		const int32 NorthHouse = Map.Add(House, Other);
		Map.Add(House, -Other);
		Map.Do({SouthTree, NorthHouse}, TOptional<FVector2D>());
		TestEqual(TEXT("Deleting things on both sides deletes all their twins"), Map.Document.Objects.Num(), 0);
	}
	{
		FMirrorMap Map;
		const int32 SouthTree = Map.Add(Tree, South);
		const int32 NorthTree = Map.Add(Tree, -South);
		const FVector2D Move(8000.0, 500.0);
		const FWorldBuilderEdit Copy = Map.Do({SouthTree}, Move);
		TestTrue(TEXT("The twin follows over the seam and keeps its key"), Map.Document.Objects.Num() == 2
		         && Map.Document.FindObject(NorthTree) && Map.Document.FindObject(NorthTree)->Position.Equals(-(South + Move), 1.0));
		TestTrue(TEXT("Undo knows the twin before and after"), Copy.Objects.Num() == 1 && Copy.Objects[0].Before.IsSet()
		         && Copy.Objects[0].After.IsSet());
		Map.Do({SouthTree, NorthTree}, FVector2D(100.0, 100.0));
		TestEqual(TEXT("Moving a thing together with its twin makes no more of them"), Map.Document.Objects.Num(), 2);
	}
	{
		// The pivot lies south of the seam and the house north of it.
		FMirrorMap Map;
		Map.Middle = FVector2D(600.0, 0.0);
		Map.Place(House, FVector2D(-100.0, 2000.0));
		TestTrue(TEXT("A house close to the seam stays"), Map.Document.Objects.Num() == 2 && Map.GetHas(House, FVector2D(-100.0, 2000.0)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAutoMirrorStartsTest, "RTS.WorldBuilder.AutoMirrorStarts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAutoMirrorStartsTest::RunTest(const FString&)
{
	using namespace WorldBuilderToolTestsPrivate;
	const FVector2D First(-10000.0, 0.0);
	FMirrorMap Map;
	Map.Document.Header.Starts = {{First, 0.f}, {-First, 180.f}};
	FWorldBuilderEdit Edit;
	Edit.StartsBefore = Map.Document.Header.Starts;
	const FVector2D Moved(9000.0, 4000.0);
	Map.Document.Header.Starts[0].Position = Moved;
	Edit.StartsAfter = Map.Document.Header.Starts;
	Map.Follow(Edit);
	const TArray<FWorldBuilderStart>& Starts = Map.Document.Header.Starts;
	TestTrue(TEXT("A start that is pulled over the seam takes its twin along"), Starts.Num() == 2
	         && Starts[0].Position == Moved && Starts[1].Position.Equals(-Moved, 1.0));

	const int32 Unit = Map.Add(Tree, Moved);
	Map.Document.FindObject(Unit)->Owner = EWorldBuilderOwner::Player2;
	Map.Document.Header.Starts.Add({FVector2D(0.0, 9000.0), 0.f});
	FWorldBuilderEdit Removed;
	WorldBuilderStartOwners::RemoveStart(Map.Document, 0, Removed);
	TestTrue(TEXT("Units follow the new number of their start"),
	         Map.Document.FindObject(Unit)->Owner == EWorldBuilderOwner::Player1 && Removed.Objects.Num() == 1);
	FWorldBuilderEdit Swapped;
	WorldBuilderStartOwners::SwapStarts(Map.Document, 0, 1, Swapped);
	TestTrue(TEXT("Units stay with the base when two players swap"),
	         Map.Document.FindObject(Unit)->Owner == EWorldBuilderOwner::Player2 && Starts[1].Position.Equals(-Moved, 1.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderHistoryStepsTest, "RTS.WorldBuilder.HistorySteps",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderHistoryStepsTest::RunTest(const FString&)
{
	constexpr int32 StepsMade = 230;
	constexpr int32 EditsPerStep = 3;
	FWorldBuilderHistory History;
	for (int32 Index = 0; Index < StepsMade * EditsPerStep; ++Index)
	{
		FWorldBuilderEdit Edit;
		Edit.LightingBefore = FWorldBuilderLighting();
		Edit.LightingAfter = FWorldBuilderLighting();
		Edit.bFollowsPrevious = Index % EditsPerStep != 0;
		History.Add(MoveTemp(Edit));
	}
	constexpr int32 StepsKept = 200;
	TestEqual(TEXT("The oldest steps go as a whole"), History.GetUndoCount(), StepsKept * EditsPerStep);
	FWorldBuilderDocument Document;
	FWorldBuilderTerrainData Terrain;
	const FWorldBuilderEdit* First = nullptr;
	while (const FWorldBuilderEdit* const Edit = History.Undo(Document, Terrain))
	{
		First = Edit;
	}
	TestTrue(TEXT("The first one left begins a step"), First && not First->bFollowsPrevious);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMirrorOwnerTest, "RTS.WorldBuilder.MirrorOwner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderMirrorOwnerTest::RunTest(const FString&)
{
	const FVector2D FirstStart(-10000.0, 500.0);
	const FVector2D UnitPlace(-8000.0, 3000.0);
	FWorldBuilderDocument Document;
	Document.Header.Type = EWorldBuilderMapType::Skirmish;
	// The second player begins in the south: mirroring the south must not make it the first one.
	Document.Header.Starts = {{FVector2D(9000.0, 0.0), 180.f}, {FirstStart, 0.f}};
	FWorldBuilderObject Unit;
	Unit.Key = Document.TakeKey();
	Unit.CatalogId = TEXT("unit_test");
	Unit.Position = UnitPlace;
	Unit.Owner = EWorldBuilderOwner::Player2;
	Document.Objects = {Unit};
	FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Skirmish);
	Options.Side = WorldBuilderMirror::FindSide(Options, FirstStart);
	FWorldBuilderEdit Edit;
	WorldBuilderMirror::MirrorContent(Options, [](const FName) { return FVector2D::ZeroVector; }, Document, Edit);
	TestEqual(TEXT("There are still two starts"), Document.Header.Starts.Num(), 2);
	TestTrue(TEXT("The second start keeps its number"), Document.Header.Starts[1].Position == FirstStart);
	TestTrue(TEXT("The first one moves to the mirrored place"), Document.Header.Starts[0].Position.Equals(-FirstStart, 1.0));
	const FWorldBuilderObject* const Copy = Document.Objects.FindByPredicate([&Unit](const FWorldBuilderObject& Each) { return Each.Key != Unit.Key; });
	TestTrue(TEXT("The copy belongs to the player on its side"), Copy && Copy->Owner == EWorldBuilderOwner::Player1
	         && Copy->Position.Equals(-UnitPlace, 1.0));
	return true;
}

#endif
