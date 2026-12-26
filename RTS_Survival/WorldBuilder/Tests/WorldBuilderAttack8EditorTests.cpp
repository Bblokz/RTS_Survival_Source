// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the editor itself, with the mouse and buttons of the object tool: rows, the scatter brush, turning, sizing,
// snapping and replacing at the edges and limits of a map. There is no world: the editor gets a terrain, a stage and a road
// actor that are only objects in memory, and the sizes of the models are given, so nothing is loaded or drawn.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderObjectCounts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

// UWorldBuilderEditor::Begin needs the landscape of a level; a test puts the parts in their places by itself.
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, GWorldBuilderAttack8Terrain, UWorldBuilderEditor, M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, GWorldBuilderAttack8Stage, UWorldBuilderEditor, M_Stage);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, GWorldBuilderAttack8Roads, UWorldBuilderEditor, M_RoadMeshes);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack8Catalog, UWorldBuilderEditor, M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, GWorldBuilderAttack8Document, UWorldBuilderEditor, M_Document);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSet<int32>, GWorldBuilderAttack8Selection, UWorldBuilderEditor, M_Selection);
UE_DEFINE_PRIVATE_MEMBER_PTR(FWorldBuilderViewOptions, GWorldBuilderAttack8View, UWorldBuilderEditor, M_View);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack8TerrainScale, UWorldBuilderTerrain, M_LandscapeScale);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack8TerrainOrigin, UWorldBuilderTerrain, M_Origin);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack8StageCatalog, AWorldBuilderObjectStage,
                             M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack8StageTerrain, AWorldBuilderObjectStage,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderModelLibrary>, GWorldBuilderAttack8StageModels, AWorldBuilderObjectStage,
                             M_Models);
UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<FName, FWorldBuilderObjectModel>), GWorldBuilderAttack8Models, UWorldBuilderModelLibrary,
                             M_Models);

namespace WorldBuilderAttack8EditorPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float FrameSeconds = 0.05f;
	const FName LandscapeId(TEXT("WBAttack8_Land"));
	const FName WallId(TEXT("WBAttack8_wall"));
	const FName EndWallId(TEXT("WBAttack8_wall_pivot_at_end"));
	const FName BarrelId(TEXT("WBAttack8_barrel"));
	const FName TreeId(TEXT("WBAttack8_tree"));

	struct FThing
	{
		FName Id;
		EWorldBuilderCategory Category;
		FBox Bounds;
	};

	/** Two walls of 4 m, one with its pivot in the middle and one with it at its end, a barrel and a tree. */
	TArray<FThing> GetThings()
	{
		return {
			{WallId, EWorldBuilderCategory::Walls, FBox(FVector(-200.0, -20.0, 0.0), FVector(200.0, 20.0, 200.0))},
			{EndWallId, EWorldBuilderCategory::Walls, FBox(FVector(0.0, -20.0, 0.0), FVector(400.0, 20.0, 200.0))},
			{BarrelId, EWorldBuilderCategory::Props, FBox(FVector(-40.0, -40.0, 0.0), FVector(40.0, 40.0, 100.0))},
			{TreeId, EWorldBuilderCategory::Trees, FBox(FVector(-100.0, -100.0, 0.0), FVector(100.0, 100.0, 800.0))}
		};
	}

	/** An editor with an empty small map. */
	struct FBuilder
	{
		UWorldBuilderEditor& Editor;
		UWorldBuilderTerrain& Terrain;
		AWorldBuilderObjectStage& Stage;
		TSharedRef<FWorldBuilderDocument> Document;

		/** @param RealCatalog What the editor places; without it the things of this test, and only these have a size. */
		explicit FBuilder(const UWorldBuilderCatalog* const RealCatalog = nullptr)
			: Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
			, Terrain(*NewObject<UWorldBuilderTerrain>(GetTransientPackage()))
			, Stage(*NewObject<AWorldBuilderObjectStage>(GetTransientPackage()))
			, Document(FWorldBuilderDocument::MakeNew(TEXT("WBAttack8_Editor"), LandscapeId, WorldBuilderLimits::SmallMapComponents))
		{
			constexpr int32 Quads = 16;
			const double Half = GetHalf();
			Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {});
			Terrain.*GWorldBuilderAttack8TerrainScale = FVector(Half * 2.0 / Quads, Half * 2.0 / Quads, 1.0);
			Terrain.*GWorldBuilderAttack8TerrainOrigin = FVector(-Half, -Half, 0.0);

			UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			UWorldBuilderModelLibrary* const Models = NewObject<UWorldBuilderModelLibrary>(GetTransientPackage());
			for (const FThing& Thing : RealCatalog ? TArray<FThing>() : GetThings())
			{
				AddThing(Thing, *Catalog, *Models);
			}
			Stage.*GWorldBuilderAttack8StageCatalog = Catalog;
			Stage.*GWorldBuilderAttack8StageTerrain = &Terrain;
			Stage.*GWorldBuilderAttack8StageModels = Models;
			Editor.*GWorldBuilderAttack8Terrain = &Terrain;
			Editor.*GWorldBuilderAttack8Stage = &Stage;
			Editor.*GWorldBuilderAttack8Roads = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
			Editor.*GWorldBuilderAttack8Catalog = RealCatalog ? RealCatalog : Catalog;
			Editor.*GWorldBuilderAttack8Document = Document.ToSharedPtr();
			Editor.GetSettings().Tool = EWorldBuilderTool::Objects;
		}

		double GetHalf() const { return Document->Header.GetHalfExtentCm(); }

		static void AddThing(const FThing& Thing, UWorldBuilderCatalog& Catalog, UWorldBuilderModelLibrary& Models)
		{
			FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
			Entry.Id = Thing.Id;
			Entry.Category = Thing.Category;
			Entry.bCanScatter = Thing.Category == EWorldBuilderCategory::Trees;
			FWorldBuilderObjectModel Model;
			Model.Bounds = Thing.Bounds;
			(Models.*GWorldBuilderAttack8Models).Add(Thing.Id, Model);
		}

		/** The mouse on the ground, seen from straight above. */
		static FWorldBuilderPointer PointAt(const FVector2D& Place)
		{
			constexpr double EyeCm = 20000.0;
			FWorldBuilderPointer Pointer;
			Pointer.bIsOnGround = true;
			Pointer.Ground = FVector(Place, 0.0);
			Pointer.RayStart = FVector(Place, EyeCm);
			return Pointer;
		}

		/** Presses the mouse at the first place, moves over the others and lets go at the last one. */
		void Drag(const TArray<FVector2D>& Places)
		{
			Editor.PressPrimary(PointAt(Places[0]));
			for (const FVector2D& Place : Places)
			{
				Editor.HoldPrimary(PointAt(Place), FrameSeconds);
			}
			Editor.ReleasePrimary(PointAt(Places.Last()));
		}

		int32 Put(const FName Id, const FVector2D& Place)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Id;
			Object.Position = Place;
			const int32 Key = Document->AddObject(Object);
			Stage.SyncObject(Key, Document->FindObject(Key));
			return Key;
		}

		TArray<FVector2D> GetPlaces() const
		{
			TArray<FVector2D> Places;
			for (const FWorldBuilderObject& Object : Document->Objects)
			{
				Places.Add(Object.Position);
			}
			return Places;
		}
	};

	/** @return Where the two short sides of a wall are on the map, tilt and size included. */
	TArray<FVector2D> GetWallEnds(const FWorldBuilderObject& Wall)
	{
		const TArray<FThing> Things = GetThings();
		const FThing* const Thing = Things.FindByPredicate([&Wall](const FThing& Each) { return Each.Id == Wall.CatalogId; });
		TArray<FVector2D> Ends;
		for (const double End : {Thing ? Thing->Bounds.Min.X : 0.0, Thing ? Thing->Bounds.Max.X : 0.0})
		{
			Ends.Add(Wall.Position + FVector2D(Wall.GetRotation().RotateVector(FVector(End, 0.0, 0.0) * Wall.GetFullScale())));
		}
		return Ends;
	}

	/** @return The smallest distance between an end of one wall and an end of the other. */
	double GetGap(const FWorldBuilderObject& One, const FWorldBuilderObject& Other)
	{
		double Gap = TNumericLimits<double>::Max();
		for (const FVector2D& End : GetWallEnds(One))
		{
			for (const FVector2D& OtherEnd : GetWallEnds(Other))
			{
				Gap = FMath::Min(Gap, FVector2D::Distance(End, OtherEnd));
			}
		}
		return Gap;
	}

	double GetNearestPair(const TArray<FVector2D>& Places)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 One = 0; One < Places.Num(); ++One)
		{
			for (int32 Other = One + 1; Other < Places.Num(); ++Other)
			{
				Nearest = FMath::Min(Nearest, FVector2D::Distance(Places[One], Places[Other]));
			}
		}
		return Nearest;
	}

	/** @return The first thing of a part of the catalog that is not this one. */
	FName FindOfPalette(const UWorldBuilderCatalog& Catalog, const EWorldBuilderPalette Palette, const FName Besides)
	{
		const FWorldBuilderCatalogEntry* const Entry = Catalog.Entries.FindByPredicate([&](const FWorldBuilderCatalogEntry& Each)
		{
			return Each.GetPalette() == Palette && Each.Id != Besides;
		});
		return Entry ? Entry->Id : FName();
	}

	void Fill(FWorldBuilderDocument& Document, const FName Id, const int32 Count)
	{
		constexpr int32 PerRow = 160;
		constexpr double StepCm = 300.0;
		constexpr double FirstCm = -24000.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Id;
			Object.Position = FVector2D(FirstCm) + FVector2D(Index % PerRow, Index / PerRow) * StepCm;
			Document.AddObject(Object);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8ReplaceFullTest, "RTS.WorldBuilder.Attack8.ReplaceOnAFullMap",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * "The map cannot hold more than 16384 objects and 8096 doodads." On a map with that many, the player selects one object,
 * chooses "Replace with..." and clicks a picture under Decals, doodads. That gives one doodad too many and room for one more
 * object, and with that object the file holds more than a map may have: it is saved, and can never be opened again.
 */
bool FWorldBuilderAttack8ReplaceFullTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("The catalog"), Catalog))
	{
		return true;
	}
	const FName Object = FindOfPalette(*Catalog, EWorldBuilderPalette::Objects, NAME_None);
	const FName Another = FindOfPalette(*Catalog, EWorldBuilderPalette::Objects, Object);
	const FName Doodad = FindOfPalette(*Catalog, EWorldBuilderPalette::Doodads, NAME_None);
	FBuilder Builder(Catalog);
	FWorldBuilderDocument& Document = *Builder.Document;
	Fill(Document, Object, WorldBuilderLimits::MaxObjects);
	Fill(Document, Doodad, WorldBuilderLimits::MaxDoodads);
	Builder.Editor.*GWorldBuilderAttack8Selection = {Document.Objects[0].Key};
	Builder.Editor.ReplaceSelection(Doodad);
	const FWorldBuilderObjectCounts Replaced = WorldBuilderObjectCounts::Count(Document.Objects);
	TestTrue(FString::Printf(TEXT("Replaced: %d objects of %d, %d doodads of %d"), Replaced.Objects, WorldBuilderLimits::MaxObjects,
	                         Replaced.Doodads, WorldBuilderLimits::MaxDoodads), Replaced.GetFits());

	Builder.Editor.GetSettings().Tool = EWorldBuilderTool::Objects;
	Builder.Editor.ChooseObject(Another);
	Builder.Drag({FVector2D::ZeroVector});
	TestTrue(FString::Printf(TEXT("%d things on the map, at most %d fit into a file"), Document.Objects.Num(),
	                         WorldBuilderLimits::MaxPlaced), Document.Objects.Num() <= WorldBuilderLimits::MaxPlaced);
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Document.ToBytes(), Error);
	TestTrue(TEXT("The saved map can be opened again: ") + Error.ToString(), Opened.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8BiggerTest, "RTS.WorldBuilder.Attack8.BiggerThanTheFileKeeps",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * The player stretches a wall with the blocks of the gizmo as far as it goes, and then clicks "Bigger" or "Smaller" a few
 * times. The buttons go on past the limit of a side. After saving and opening the map the wall has another size than it had
 * on the screen, so there is a hole in the fence or a wall across the road.
 */
bool FWorldBuilderAttack8BiggerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	constexpr float BiggerStep = 1.25f;
	constexpr int32 Clicks = 4;
	constexpr double Tolerance = 0.01;
	for (const float Factor : {BiggerStep, 1.f / BiggerStep})
	{
		FBuilder Builder;
		const int32 Key = Builder.Put(WallId, FVector2D::ZeroVector);
		FWorldBuilderObject* const Wall = Builder.Document->FindObject(Key);
		Wall->Stretch = FVector(WorldBuilderLimits::MaxObjectSideScale, WorldBuilderLimits::MinObjectSideScale, 1.0);
		Builder.Editor.*GWorldBuilderAttack8Selection = {Key};
		for (int32 Click = 0; Click < Clicks; ++Click)
		{
			Builder.Editor.ScaleSelection(Factor);
		}
		const FVector OnScreen = Builder.Document->FindObject(Key)->GetFullScale();
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Builder.Document->ToBytes(), Error);
		const FWorldBuilderObject* const Same = Opened.IsValid() ? Opened->FindObject(Key) : nullptr;
		if (not TestNotNull(TEXT("The wall is in the file"), Same))
		{
			return true;
		}
		TestTrue(FString::Printf(TEXT("%s: size on the screen %s, after opening the map %s"),
		                         Factor > 1.f ? TEXT("Bigger") : TEXT("Smaller"), *OnScreen.ToString(),
		                         *Same->GetFullScale().ToString()), Same->GetFullScale().Equals(OnScreen, Tolerance));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8TurnAtEdgeTest, "RTS.WorldBuilder.Attack8.TurnAGroupAtTheEdge",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * The player selects a row of barrels near the edge of the map and clicks "Turn right". The barrels that would leave the map
 * are pushed back one by one and the row is bent. Turned with the arc of the gizmo the same group moves back as a whole.
 */
bool FWorldBuilderAttack8TurnAtEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	constexpr double StepCm = 1000.0;
	constexpr double FromEdgeCm = 100.0;
	constexpr float TurnStep = 45.f;
	constexpr double ToleranceCm = 1.0;
	FBuilder Builder;
	const double Y = Builder.GetHalf() - FromEdgeCm;
	for (const double X : {-StepCm, 0.0, StepCm})
	{
		Builder.Put(BarrelId, FVector2D(X, Y));
	}
	const TArray<FVector2D> Before = Builder.GetPlaces();
	Builder.Editor.SelectAll();
	Builder.Editor.RotateSelection(TurnStep);
	const TArray<FVector2D> After = Builder.GetPlaces();
	TestFalse(TEXT("The row has turned"), After[0].Equals(Before[0], ToleranceCm));
	for (int32 One = 0; One < Before.Num(); ++One)
	{
		for (int32 Other = One + 1; Other < Before.Num(); ++Other)
		{
			const double Was = FVector2D::Distance(Before[One], Before[Other]);
			const double Is = FVector2D::Distance(After[One], After[Other]);
			TestTrue(FString::Printf(TEXT("Barrels %d and %d were %.0f cm apart and are %.0f"), One + 1, Other + 1, Was, Is),
			         FMath::IsNearlyEqual(Was, Is, ToleranceCm));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8ScatterAtEdgeTest, "RTS.WorldBuilder.Attack8.ScatterAtTheEdge",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * The player paints a forest into the corner of the map with one tree per 100 square metres. Trees that fall outside are put
 * on the border without looking whether one stands there, so dozens of trees stand in each other along it.
 */
bool FWorldBuilderAttack8ScatterAtEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	constexpr int32 Seed = 8;
	constexpr int32 Strokes = 10;
	constexpr double MoveCm = 1000.0;
	// Two trees with crowns of 2 m; in the open the brush keeps them 5 m apart.
	constexpr double LeastCm = 100.0;
	const TPair<double, const TCHAR*> Places[] = {{0.0, TEXT("in the middle")}, {1.0, TEXT("in the corner")}};
	for (const TPair<double, const TCHAR*>& Place : Places)
	{
		FMath::RandInit(Seed);
		FMath::SRandInit(Seed);
		FBuilder Builder;
		Builder.Editor.GetSettings().bScatter = true;
		Builder.Editor.ChooseObject(TreeId);
		const FVector2D Corner = FVector2D(Builder.GetHalf()) * Place.Key;
		TArray<FVector2D> Path;
		for (int32 Stroke = 0; Stroke < Strokes; ++Stroke)
		{
			Path.Add(Stroke % 2 == 0 ? Corner : Corner - FVector2D(MoveCm, 0.0));
		}
		Builder.Drag(Path);
		const TArray<FVector2D> Trees = Builder.GetPlaces();
		TestTrue(FString::Printf(TEXT("Trees were placed %s"), Place.Value), Trees.Num() > 1);
		const double Nearest = GetNearestPair(Trees);
		TestTrue(FString::Printf(TEXT("seed %d: of %d trees %s the nearest two are %.0f cm apart, at least %.0f expected"), Seed,
		                         Trees.Num(), Place.Value, Nearest, LeastCm), Nearest >= LeastCm);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8SnapAtEdgeTest, "RTS.WorldBuilder.Attack8.SnapAGroupAtTheEdge",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * "Snap to grid" is on and the player drags two barrels that stand on the grid to the edge of the map. One barrel stops on
 * the last line of the grid; two are stopped by the edge itself, and from then on they stand beside the grid.
 */
bool FWorldBuilderAttack8SnapAtEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	constexpr double ToleranceCm = 0.5;
	constexpr double ApartCm = 1000.0;
	for (const int32 Count : {1, 2})
	{
		FBuilder Builder;
		(Builder.Editor.*GWorldBuilderAttack8View).bSnaps = true;
		const double GridCm = (Builder.Editor.*GWorldBuilderAttack8View).GetGridSizeCm();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Builder.Put(BarrelId, FVector2D(Index * ApartCm, 0.0));
		}
		Builder.Editor.SelectAll();
		Builder.Drag({FVector2D::ZeroVector, FVector2D(Builder.GetHalf() * 0.5, 0.0), FVector2D(Builder.GetHalf(), 0.0)});
		const TArray<FVector2D> Places = Builder.GetPlaces();
		TestTrue(FString::Printf(TEXT("%d dragged to the edge"), Count), Places[0].X > Builder.GetHalf() * 0.5);
		for (const FVector2D& Place : Places)
		{
			const double Off = FMath::Abs(Place.X - FMath::GridSnap(Place.X, GridCm));
			TestTrue(FString::Printf(TEXT("%d barrels at the edge: x is %.0f, that is %.0f cm beside the grid of %.0f"), Count, Place.X,
			                         Off, GridCm), Off < ToleranceCm);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8RowFromEdgeTest, "RTS.WorldBuilder.Attack8.RowFromTheEdge",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * "Drag for a row: walls and fences join end to end." The player starts a row right at the edge of the map and draws
 * inwards. The pivot of many walls is at their end; when that end is the one outside, the first wall is pushed into the map
 * and stands in the second one.
 */
bool FWorldBuilderAttack8RowFromEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	constexpr double LengthCm = 2400.0;
	constexpr double ToleranceCm = 12.0;
	for (const float Yaw : {0.f, 180.f})
	{
		FBuilder Builder;
		Builder.Editor.GetSettings().PlaceYaw = Yaw;
		Builder.Editor.ChooseObject(EndWallId);
		const double Edge = Builder.GetHalf();
		Builder.Drag({FVector2D(Edge, 0.0), FVector2D(Edge - LengthCm * 0.5, 0.0), FVector2D(Edge - LengthCm, 0.0)});
		const TArray<FWorldBuilderObject>& Walls = Builder.Document->Objects;
		TestTrue(FString::Printf(TEXT("turn %.0f: there is a row"), Yaw), Walls.Num() > 3);
		for (int32 Index = 1; Index < Walls.Num(); ++Index)
		{
			const double Gap = GetGap(Walls[Index - 1], Walls[Index]);
			TestTrue(FString::Printf(TEXT("turn %.0f: the ends of walls %d and %d are %.0f cm apart"), Yaw, Index, Index + 1, Gap),
			         Gap < ToleranceCm);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8RowUphillTest, "RTS.WorldBuilder.Attack8.RowGoesOnUphill",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * The player draws a wall up a hill, lets go, and goes on from its end with a second row. On flat ground the second row starts
 * exactly there. On a hill the walls lean and reach less far, but the free end is looked for as if they stood upright: there
 * is a gap in the wall.
 */
bool FWorldBuilderAttack8RowUphillTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	constexpr double LengthCm = 2000.0;
	constexpr double ToleranceCm = 10.0;
	for (const float Slope : {0.f, 0.6f})
	{
		FBuilder Builder;
		FWorldBuilderTerrainData& Ground = Builder.Terrain.GetMutableData();
		const FIntPoint Count = Ground.GetVertexCount();
		const double QuadCm = Builder.GetHalf() * 2.0 / Ground.GetQuadCount().X;
		for (int32 Index = 0; Index < Count.X * Count.Y; ++Index)
		{
			Ground.GetMutableHeights()[Index] = static_cast<float>((Index % Count.X) * QuadCm - Builder.GetHalf()) * Slope;
		}
		Builder.Editor.ChooseObject(WallId);
		Builder.Drag({FVector2D::ZeroVector, FVector2D(LengthCm, 0.0)});
		const int32 FirstRow = Builder.Document->Objects.Num();
		if (not TestTrue(TEXT("There is a first row"), FirstRow > 2))
		{
			return true;
		}
		const FWorldBuilderObject LastWall = Builder.Document->Objects.Last();
		const double EndX = GetWallEnds(LastWall)[1].X;
		Builder.Drag({FVector2D(EndX, 0.0), FVector2D(EndX + LengthCm, 0.0)});
		if (not TestTrue(TEXT("There is a second row"), Builder.Document->Objects.Num() > FirstRow + 1))
		{
			return true;
		}
		const double Gap = GetGap(LastWall, Builder.Document->Objects[FirstRow]);
		TestTrue(FString::Printf(TEXT("slope %.1f: %.0f cm between the end of the wall and the row that goes on"), Slope, Gap),
		         Gap < ToleranceCm);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8RandomTurnTest, "RTS.WorldBuilder.Attack8.RandomTurnInARow",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * The player ticks "Random rotation" and drags a row of barrels, so they do not look lined up by a machine. Only walls and
 * fences are said to join end to end; but barrels, crates and craters count as walls too, and all of them look the same way.
 */
bool FWorldBuilderAttack8RandomTurnTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	constexpr double LengthCm = 3000.0;
	for (const FName Id : {TreeId, BarrelId})
	{
		FBuilder Builder;
		Builder.Editor.GetSettings().bRandomYaw = true;
		Builder.Editor.ChooseObject(Id);
		Builder.Drag({FVector2D::ZeroVector, FVector2D(LengthCm, 0.0)});
		TSet<int32> Turns;
		for (const FWorldBuilderObject& Object : Builder.Document->Objects)
		{
			Turns.Add(FMath::RoundToInt32(Object.Yaw));
		}
		TestTrue(TEXT("There is a row of ") + Id.ToString(), Builder.Document->Objects.Num() > 5);
		TestTrue(FString::Printf(TEXT("%d of %s look in %d directions, more than 2 expected"), Builder.Document->Objects.Num(),
		                         *Id.ToString(), Turns.Num()), Turns.Num() > 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8RowStepTest, "RTS.WorldBuilder.Attack8.RowIsOneStep",
	WorldBuilderAttack8EditorPrivate::Flags)

/**
 * The player draws a row, goes back and forth with it and stops it with the right mouse button: nothing is left, also not in
 * the undo history. The next row is one step for Ctrl + Z, and Ctrl + Y brings back the same walls.
 */
bool FWorldBuilderAttack8RowStepTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8EditorPrivate;
	const TArray<FVector2D> BackAndForth = {
		FVector2D::ZeroVector, FVector2D(2000.0, 0.0), FVector2D(300.0, 0.0), FVector2D(3000.0, 100.0), FVector2D(3000.0, 2000.0)
	};
	FBuilder Builder;
	Builder.Put(WallId, FVector2D(-5000.0, 0.0));
	const TArray<FWorldBuilderObject> Before = Builder.Document->Objects;
	Builder.Editor.ChooseObject(WallId);
	Builder.Editor.PressPrimary(FBuilder::PointAt(BackAndForth[0]));
	for (const FVector2D& Place : BackAndForth)
	{
		Builder.Editor.HoldPrimary(FBuilder::PointAt(Place), FrameSeconds);
	}
	TestTrue(TEXT("The row is shown while the mouse draws it"), Builder.Document->Objects.Num() > Before.Num() + 5);
	Builder.Editor.Cancel();
	Builder.Editor.HoldPrimary(FBuilder::PointAt(BackAndForth[1]), FrameSeconds);
	Builder.Editor.ReleasePrimary(FBuilder::PointAt(BackAndForth[1]));
	TestTrue(TEXT("Nothing is left of a row that was stopped"), Builder.Document->Objects == Before);
	TestFalse(TEXT("And there is nothing to undo"), Builder.Editor.GetHistory().GetCanUndo());

	Builder.Drag(BackAndForth);
	const TArray<FWorldBuilderObject> Row = Builder.Document->Objects;
	TestTrue(TEXT("The next row stands"), Row.Num() > Before.Num() + 5);
	TestTrue(TEXT("The counts agree with the map"), Builder.Editor.GetCounts() == WorldBuilderObjectCounts::Count(Row));
	Builder.Editor.Undo();
	TestTrue(TEXT("One undo takes away the whole row"), Builder.Document->Objects == Before);
	TestTrue(TEXT("Also from the counts"), Builder.Editor.GetCounts() == WorldBuilderObjectCounts::Count(Before));
	Builder.Editor.Redo();
	TestEqual(TEXT("Redo brings back as many walls"), Builder.Document->Objects.Num(), Row.Num());
	for (const FWorldBuilderObject& Wall : Row)
	{
		const FWorldBuilderObject* const Again = Builder.Document->FindObject(Wall.Key);
		TestTrue(FString::Printf(TEXT("Wall %d stands where it stood"), Wall.Key), Again && *Again == Wall);
	}
	return true;
}

#endif
