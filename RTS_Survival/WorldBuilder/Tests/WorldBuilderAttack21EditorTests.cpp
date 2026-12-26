// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 21: the repairs of the editor. What stands next to the case that was repaired: the corner of a square of fog beside its
// side, another order of a route beside another length, Redo beside Undo, and copies near the edge of the map with "Snap to grid".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFogEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

// UWorldBuilderEditor::Begin needs the landscape of a level; a test puts the parts in their places by itself.
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, GWorldBuilderAttack21Terrain, UWorldBuilderEditor, M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, GWorldBuilderAttack21Stage, UWorldBuilderEditor, M_Stage);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, GWorldBuilderAttack21Roads, UWorldBuilderEditor, M_RoadMeshes);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, GWorldBuilderAttack21Fog, UWorldBuilderEditor, M_FogSheets);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderLampLights>, GWorldBuilderAttack21Lamps, UWorldBuilderEditor, M_LampLights);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack21Catalog, UWorldBuilderEditor, M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, GWorldBuilderAttack21Document, UWorldBuilderEditor, M_Document);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSet<int32>, GWorldBuilderAttack21Selection, UWorldBuilderEditor, M_Selection);
UE_DEFINE_PRIVATE_MEMBER_PTR(FWorldBuilderViewOptions, GWorldBuilderAttack21View, UWorldBuilderEditor, M_View);
UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), GWorldBuilderAttack21AddEdit, UWorldBuilderEditor, AddEdit);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack21TerrainScale, UWorldBuilderTerrain, M_LandscapeScale);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack21TerrainOrigin, UWorldBuilderTerrain, M_Origin);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack21RoadTerrain, AWorldBuilderRoadMeshes,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack21FogTerrain, AWorldBuilderFogSheets,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack21StageCatalog, AWorldBuilderObjectStage,
                             M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack21StageTerrain, AWorldBuilderObjectStage,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderModelLibrary>, GWorldBuilderAttack21StageModels, AWorldBuilderObjectStage,
                             M_Models);
UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<FName, FWorldBuilderObjectModel>), GWorldBuilderAttack21Models, UWorldBuilderModelLibrary,
                             M_Models);

namespace WorldBuilderAttack21EditorPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double CloseCm = 1.0;
	const FName BarrelId(TEXT("WBAttack21_barrel"));

	/** An editor with an empty small mission and one kind of thing to place. */
	struct FBench
	{
		UWorldBuilderEditor& Editor;
		UWorldBuilderTerrain& Terrain;
		AWorldBuilderObjectStage& Stage;
		TSharedRef<FWorldBuilderDocument> Document;

		FBench()
			: Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
			, Terrain(*NewObject<UWorldBuilderTerrain>(GetTransientPackage()))
			, Stage(*NewObject<AWorldBuilderObjectStage>(GetTransientPackage()))
			, Document(FWorldBuilderDocument::MakeNew(TEXT("WBAttack21"), TEXT("WBAttack21_Land"), WorldBuilderLimits::SmallMapComponents))
		{
			constexpr int32 Quads = 16;
			const double Half = GetHalf();
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
			Terrain.*GWorldBuilderAttack21TerrainScale = FVector(Half * 2.0 / Quads, Half * 2.0 / Quads, 1.0);
			Terrain.*GWorldBuilderAttack21TerrainOrigin = FVector(-Half, -Half, 0.0);
			UWorldBuilderCatalog& Catalog = MakeCatalog();
			Editor.*GWorldBuilderAttack21Terrain = &Terrain;
			Editor.*GWorldBuilderAttack21Stage = &Stage;
			Editor.*GWorldBuilderAttack21Catalog = &Catalog;
			Editor.*GWorldBuilderAttack21Document = Document.ToSharedPtr();
			Editor.GetSettings().Tool = EWorldBuilderTool::Objects;
			MakeScreen();
			BeginTools(Catalog);
		}

		double GetHalf() const { return Document->Header.GetHalfExtentCm(); }

		UWorldBuilderCatalog& MakeCatalog() const
		{
			UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			UWorldBuilderModelLibrary& Models = *NewObject<UWorldBuilderModelLibrary>(GetTransientPackage());
			FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
			Entry.Id = BarrelId;
			Entry.Category = EWorldBuilderCategory::Props;
			FWorldBuilderObjectModel Model;
			Model.Bounds = FBox(FVector(-40.0, -40.0, 0.0), FVector(40.0, 40.0, 100.0));
			(Models.*GWorldBuilderAttack21Models).Add(BarrelId, Model);
			Stage.*GWorldBuilderAttack21StageCatalog = &Catalog;
			Stage.*GWorldBuilderAttack21StageTerrain = &Terrain;
			Stage.*GWorldBuilderAttack21StageModels = &Models;
			return Catalog;
		}

		void MakeScreen() const
		{
			AWorldBuilderRoadMeshes* const Roads = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
			Roads->*GWorldBuilderAttack21RoadTerrain = &Terrain;
			// Without its material it shows no fog, so it makes no components.
			AWorldBuilderFogSheets* const Fog = NewObject<AWorldBuilderFogSheets>(GetTransientPackage());
			Fog->*GWorldBuilderAttack21FogTerrain = &Terrain;
			Editor.*GWorldBuilderAttack21Roads = Roads;
			Editor.*GWorldBuilderAttack21Fog = Fog;
			Editor.*GWorldBuilderAttack21Lamps = NewObject<AWorldBuilderLampLights>(GetTransientPackage());
		}

		/** As UWorldBuilderEditor::Begin does it. */
		void BeginTools(const UWorldBuilderCatalog& Catalog)
		{
			UWorldBuilderEditor* const Owner = &Editor;
			const auto Add = [Owner](FWorldBuilderEdit&& Edit)
			{
				constexpr bool bMayMirror = true;
				(Owner->*GWorldBuilderAttack21AddEdit)(MoveTemp(Edit), bMayMirror);
			};
			Editor.GetMission().Begin(*Document, Catalog, Add);
			Editor.GetRoads().Begin(*Document, Add, [] {});
			Editor.GetFog().Begin(*Document, Add, [] {});
			Editor.GetLamps().Begin(*Document, [](const FVector2D&) { return 0.0; }, Add, [] {});
		}

		/** One click with the thing in the hand of the player. */
		void Place(const FVector2D& Where)
		{
			constexpr double EyeCm = 20000.0;
			constexpr float FrameSeconds = 0.05f;
			FWorldBuilderPointer Pointer;
			Pointer.bIsOnGround = true;
			Pointer.Ground = FVector(Where, 0.0);
			Pointer.RayStart = FVector(Where, EyeCm);
			Editor.GetSettings().PlaceId = BarrelId;
			Editor.PressPrimary(Pointer);
			Editor.HoldPrimary(Pointer, FrameSeconds);
			Editor.ReleasePrimary(Pointer);
			Editor.GetSettings().PlaceId = NAME_None;
		}

		/** Puts a thing on the map that was there before. */
		int32 Put(const FVector2D& Where)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = BarrelId;
			Object.Position = Where;
			const int32 Key = Document->AddObject(Object);
			Stage.SyncObject(Key, Document->FindObject(Key));
			return Key;
		}

		void SelectOnly(const int32 Key)
		{
			(Editor.*GWorldBuilderAttack21Selection).Reset();
			(Editor.*GWorldBuilderAttack21Selection).Add(Key);
		}
	};

	double GetFromGrid(const double Side, const double SizeCm)
	{
		return FMath::Abs(Side - FMath::RoundToDouble(Side / SizeCm) * SizeCm);
	}
}

/**
 * A square of fog lies with its middle at the eastern or northern edge of the map. The player pulls its inner corner: one side over the middle
 * of the map edge, the other one along the edge. The first side has no room, so it stops. The other side has all the room of the map, but it
 * stops as well: the square only follows a small part of the mouse, or none of it when its middle is on the edge.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21FogCornerTest, "RTS.WorldBuilder.Attack21.FogCornerPulledAlongTheMapEdge",
	WorldBuilderAttack21EditorPrivate::Flags)

bool FWorldBuilderAttack21FogCornerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21EditorPrivate;
	constexpr double SideCm = 4000.0;
	constexpr double PullCm = 2000.0;
	constexpr bool bPlacesMore = false;
	for (const double FromEdgeCm : {PullCm, 100.0, 0.0})
	{
		FWorldBuilderDocument Document;
		Document.Header.Type = EWorldBuilderMapType::Mission;
		Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		FWorldBuilderFogEditor Fog;
		Fog.Begin(Document, [](FWorldBuilderEdit&&) {}, [] {});
		FWorldBuilderFog Square;
		Square.Key = Document.TakeKey();
		Square.SizeCm = FVector2D(SideCm, SideCm);
		Square.Position = FVector2D(Document.Header.GetHalfExtentCm() - FromEdgeCm, 0.0);
		Document.Fog.Add(Square);
		Fog.Select(Square.Key);
		const FVector2D InnerCorner = Square.Position + FVector2D(-SideCm, SideCm) * 0.5;
		Fog.Press(InnerCorner, bPlacesMore);
		Fog.Hold(InnerCorner + FVector2D(PullCm, PullCm));
		Fog.Release();
		const FWorldBuilderFog& Pulled = Document.Fog[0];
		const FString Name = FString::Printf(TEXT("Middle %.0f cm from the edge, corner pulled %.0f cm along it: "), FromEdgeCm, PullCm);
		TestEqual(Name + TEXT("length along the edge"), static_cast<double>(Pulled.SizeCm.Y), SideCm + PullCm, CloseCm);
		TestEqual(Name + TEXT("the side across from the corner stays"), Pulled.Position.Y - Pulled.SizeCm.Y * 0.5,
		          Square.Position.Y - SideCm * 0.5, CloseCm);
	}
	return true;
}

/**
 * A patrol walks to A, B and C. The player moves B up in the list, clicks the stop B on the map, sees that the old order was better and presses
 * Ctrl + Z, then Delete. The route is A, B, C again and as long as before, so the first stop stays selected, but that is A now: Delete takes
 * a stop that the player has never clicked. Only B may go, or nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21RouteOrderTest, "RTS.WorldBuilder.Attack21.StopAfterUndoOfTheRouteOrder",
	WorldBuilderAttack21EditorPrivate::Flags)

bool FWorldBuilderAttack21RouteOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21EditorPrivate;
	const FWorldBuilderStop StopA = {FVector2D(3000.0, 0.0)};
	const FWorldBuilderStop StopB = {FVector2D(6000.0, 0.0)};
	const FWorldBuilderStop StopC = {FVector2D(9000.0, 0.0)};
	const TSharedRef<FWorldBuilderDocument> Map =
		FWorldBuilderDocument::MakeNew(TEXT("WBAttack21"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	Map->Header.Type = EWorldBuilderMapType::Mission;
	FWorldBuilderGroup Patrol;
	Patrol.Key = Map->TakeKey();
	Patrol.Type = EWorldBuilderGroupType::Patrol;
	Patrol.Route = {StopA, StopB, StopC};
	Map->Mission.Groups = {Patrol};
	FWorldBuilderHistory History;
	FWorldBuilderTerrainData Ground;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Map, *NewObject<UWorldBuilderCatalog>(GetTransientPackage()),
	             [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	Editor.SelectGroup(Patrol.Key);
	Editor.MoveStopUp(1);
	if (not TestTrue(TEXT("The stop B is the first one now"), Map->Mission.Groups[0].Route[0] == StopB))
	{
		return false;
	}
	Editor.PressEnemy(StopB.Position);
	Editor.ReleaseEnemy();
	(void)History.Undo(*Map, Ground);
	Editor.CheckSelection();
	TestTrue(TEXT("Ctrl + Z brings back the order A, B, C"), Map->Mission.Groups[0].Route == Patrol.Route);
	Editor.DeleteSelected();
	if (not TestEqual(TEXT("The patrol itself is still there"), Map->Mission.Groups.Num(), 1))
	{
		return false;
	}
	const TArray<FWorldBuilderStop>& Route = Map->Mission.Groups[0].Route;
	TestTrue(FString::Printf(TEXT("Stop B was clicked, so Delete leaves stop A alone; %d stops are left"), Route.Num()), Route.Contains(StopA));
	TestTrue(TEXT("Stop B was clicked, so Delete leaves stop C alone"), Route.Contains(StopC));
	return true;
}

/**
 * The player places a barrel in the south and takes it back with Ctrl + Z. The map is empty, so both sides are equal and "Mirroring" turns on
 * without a step of its own. Ctrl + Y brings the barrel back, on one side only. Undo turns mirroring off as soon as the sides can differ, Redo
 * does not: the switch still says on, and from now on single changes are copied between sides that are not equal.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21RedoMirrorTest, "RTS.WorldBuilder.Attack21.RedoBelowTheMirrorSwitch",
	WorldBuilderAttack21EditorPrivate::Flags)

bool FWorldBuilderAttack21RedoMirrorTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21EditorPrivate;
	constexpr bool bIsOn = true;
	FBench Bench;
	FWorldBuilderMirrorOptions Options = Bench.Editor.GetMirrorOptions();
	Options.Side = EWorldBuilderMirrorSide::South;
	Bench.Editor.ChooseMirrorOptions(Options);
	Bench.Place(FVector2D(-8000.0, 2000.0));
	TestEqual(TEXT("Barrels after the click"), Bench.Document->Objects.Num(), 1);
	Bench.Editor.Undo();
	TestEqual(TEXT("Barrels after Ctrl + Z"), Bench.Document->Objects.Num(), 0);
	(void)Bench.Editor.SetIsMirrorOn(bIsOn);
	TestTrue(TEXT("Mirroring is on"), Bench.Editor.GetIsMirrorOn());
	Bench.Editor.Redo();
	const int32 Barrels = Bench.Document->Objects.Num();
	const bool bIsEqual = Barrels % 2 == 0;
	TestTrue(FString::Printf(TEXT("After Ctrl + Y mirroring is only on with equal sides; there are %d barrels and it is %s"), Barrels,
	                         Bench.Editor.GetIsMirrorOn() ? TEXT("on") : TEXT("off")), bIsEqual || not Bench.Editor.GetIsMirrorOn());
	return true;
}

/**
 * "Snap to grid" is on, with cells of 5 m, and a thing stands on the last crossing in the north-east. The player clicks it and presses Ctrl + D,
 * and does that again for a second and a third copy. The search for a free place stops the copy at the edge of the map, 2 m past the last line:
 * it is the only thing that does not stand on the grid. Before that search each copy did.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21GridCopyTest, "RTS.WorldBuilder.Attack21.DuplicateOnTheGridAtTheEdge",
	WorldBuilderAttack21EditorPrivate::Flags)

bool FWorldBuilderAttack21GridCopyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21EditorPrivate;
	constexpr int32 Copies = 3;
	FBench Bench;
	(Bench.Editor.*GWorldBuilderAttack21View).bSnaps = true;
	const double CellCm = Bench.Editor.GetView().GetGridSizeCm();
	const double LastLine = FMath::FloorToDouble(Bench.GetHalf() / CellCm) * CellCm;
	for (const FVector2D& Where : {FVector2D::ZeroVector, FVector2D(LastLine, 0.0), FVector2D(LastLine, LastLine)})
	{
		Bench.Document->Objects.Reset();
		const int32 Chosen = Bench.Put(Where);
		for (int32 Copy = 0; Copy < Copies; ++Copy)
		{
			Bench.SelectOnly(Chosen);
			Bench.Editor.DuplicateSelection();
		}
		const FString Name = FString::Printf(TEXT("Ctrl + D on a thing at (%.0f, %.0f): "), Where.X, Where.Y);
		TestEqual(Name + TEXT("how many there are"), Bench.Document->Objects.Num(), Copies + 1);
		for (const FWorldBuilderObject& Object : Bench.Document->Objects)
		{
			const double Off = FMath::Max(GetFromGrid(Object.Position.X, CellCm), GetFromGrid(Object.Position.Y, CellCm));
			TestTrue(FString::Printf(TEXT("%sone at (%.0f, %.0f) stands %.0f cm from the lines of %.0f cm, expected 0"), *Name,
			                         Object.Position.X, Object.Position.Y, Off, CellCm), Off <= CloseCm);
		}
	}
	return true;
}

#endif
