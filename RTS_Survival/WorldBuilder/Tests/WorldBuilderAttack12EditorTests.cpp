// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on undo and redo with the whole editor: every command of the map, of the mission and of the triggers is one step, and
// after Ctrl + Z and Ctrl + Y the map is byte for byte what it was. There is no world: the parts that show the map are only objects
// in memory. Roads and lamps make real components for that, so WorldBuilderAttack12ToolsTests.cpp has those.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLightFunction.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

// UWorldBuilderEditor::Begin needs the landscape of a level; a test puts the parts in their places by itself.
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, GWorldBuilderAttack12Terrain, UWorldBuilderEditor, M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, GWorldBuilderAttack12Stage, UWorldBuilderEditor, M_Stage);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, GWorldBuilderAttack12Roads, UWorldBuilderEditor, M_RoadMeshes);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, GWorldBuilderAttack12Fog, UWorldBuilderEditor, M_FogSheets);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderLampLights>, GWorldBuilderAttack12Lamps, UWorldBuilderEditor, M_LampLights);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack12Catalog, UWorldBuilderEditor, M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, GWorldBuilderAttack12Document, UWorldBuilderEditor, M_Document);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSet<int32>, GWorldBuilderAttack12Selection, UWorldBuilderEditor, M_Selection);
UE_DEFINE_PRIVATE_MEMBER_PTR(int32, GWorldBuilderAttack12Start, UWorldBuilderEditor, M_SelectedStart);
UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), GWorldBuilderAttack12AddEdit, UWorldBuilderEditor, AddEdit);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack12TerrainScale, UWorldBuilderTerrain, M_LandscapeScale);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack12TerrainOrigin, UWorldBuilderTerrain, M_Origin);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack12RoadTerrain, AWorldBuilderRoadMeshes,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack12FogTerrain, AWorldBuilderFogSheets,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack12StageCatalog, AWorldBuilderObjectStage,
                             M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack12StageTerrain, AWorldBuilderObjectStage,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderModelLibrary>, GWorldBuilderAttack12StageModels, AWorldBuilderObjectStage,
                             M_Models);
UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<FName, FWorldBuilderObjectModel>), GWorldBuilderAttack12Models, UWorldBuilderModelLibrary,
                             M_Models);

namespace WorldBuilderAttack12EditorPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float FrameSeconds = 0.05f;
	constexpr bool bIsFinal = true;
	constexpr bool bIsOn = true;
	constexpr int32 FirstLayer = 0;
	constexpr int32 SecondLayer = 1;
	const FName BarrelId(TEXT("WBAttack12_barrel"));
	const FName WallId(TEXT("WBAttack12_wall"));
	const FName TreeId(TEXT("WBAttack12_tree"));
	const FName TankId(TEXT("WBAttack12_tank"));
	const FText AnyLabel = FText::FromString(TEXT("Test"));

	struct FThing
	{
		FName Id;
		EWorldBuilderCategory Category;
		FBox Bounds;
	};

	/** An editor with an empty small mission. */
	struct FBench
	{
		UWorldBuilderEditor& Editor;
		UWorldBuilderTerrain& Terrain;
		AWorldBuilderObjectStage& Stage;
		TSharedRef<FWorldBuilderDocument> Document;
		FWorldBuilderMissionEditor& Mission;
		FWorldBuilderTriggerEditor& Triggers;

		FBench()
			: Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
			, Terrain(*NewObject<UWorldBuilderTerrain>(GetTransientPackage()))
			, Stage(*NewObject<AWorldBuilderObjectStage>(GetTransientPackage()))
			, Document(FWorldBuilderDocument::MakeNew(TEXT("WBAttack12"), TEXT("WBAttack12_Land"), WorldBuilderLimits::SmallMapComponents))
			, Mission(Editor.GetMission())
			, Triggers(Editor.GetMission().GetTriggers())
		{
			constexpr int32 Quads = 16;
			const double Half = Document->Header.GetHalfExtentCm();
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass")), FName(TEXT("Rock"))});
			Terrain.*GWorldBuilderAttack12TerrainScale = FVector(Half * 2.0 / Quads, Half * 2.0 / Quads, 1.0);
			Terrain.*GWorldBuilderAttack12TerrainOrigin = FVector(-Half, -Half, 0.0);
			UWorldBuilderCatalog& Catalog = MakeCatalog();
			Editor.*GWorldBuilderAttack12Terrain = &Terrain;
			Editor.*GWorldBuilderAttack12Stage = &Stage;
			Editor.*GWorldBuilderAttack12Catalog = &Catalog;
			Editor.*GWorldBuilderAttack12Document = Document.ToSharedPtr();
			MakeScreen();
			BeginTools(Catalog);
		}

		UWorldBuilderCatalog& MakeCatalog()
		{
			const FBox Small(FVector(-40.0, -40.0, 0.0), FVector(40.0, 40.0, 100.0));
			const TArray<FThing> Things = {
				{BarrelId, EWorldBuilderCategory::Props, Small},
				{WallId, EWorldBuilderCategory::Walls, FBox(FVector(-200.0, -20.0, 0.0), FVector(200.0, 20.0, 200.0))},
				{TreeId, EWorldBuilderCategory::Trees, Small},
				{TankId, EWorldBuilderCategory::Tanks, FBox(FVector(-300.0, -150.0, 0.0), FVector(300.0, 150.0, 250.0))}
			};
			UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			UWorldBuilderModelLibrary& Models = *NewObject<UWorldBuilderModelLibrary>(GetTransientPackage());
			for (const FThing& Thing : Things)
			{
				FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
				Entry.Id = Thing.Id;
				Entry.Category = Thing.Category;
				Entry.bCanScatter = Thing.Category == EWorldBuilderCategory::Trees;
				FWorldBuilderObjectModel Model;
				Model.Bounds = Thing.Bounds;
				(Models.*GWorldBuilderAttack12Models).Add(Thing.Id, Model);
			}
			for (const bool bIsForPlayer : {false, true})
			{
				FWorldBuilderUnitEntry& Unit = Catalog.Units.AddDefaulted_GetRef();
				Unit.Id = bIsForPlayer ? FName(TEXT("WBAttack12_german")) : FName(TEXT("WBAttack12_soviet"));
				Unit.bIsForPlayer = bIsForPlayer;
			}
			Stage.*GWorldBuilderAttack12StageCatalog = &Catalog;
			Stage.*GWorldBuilderAttack12StageTerrain = &Terrain;
			Stage.*GWorldBuilderAttack12StageModels = &Models;
			return Catalog;
		}

		void MakeScreen() const
		{
			AWorldBuilderRoadMeshes* const Roads = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
			Roads->*GWorldBuilderAttack12RoadTerrain = &Terrain;
			// Without its material it shows no fog, so it makes no components.
			AWorldBuilderFogSheets* const Fog = NewObject<AWorldBuilderFogSheets>(GetTransientPackage());
			Fog->*GWorldBuilderAttack12FogTerrain = &Terrain;
			Editor.*GWorldBuilderAttack12Roads = Roads;
			Editor.*GWorldBuilderAttack12Fog = Fog;
			Editor.*GWorldBuilderAttack12Lamps = NewObject<AWorldBuilderLampLights>(GetTransientPackage());
		}

		/** As UWorldBuilderEditor::Begin does it. */
		void BeginTools(const UWorldBuilderCatalog& Catalog)
		{
			UWorldBuilderEditor* const Owner = &Editor;
			const auto Add = [Owner](FWorldBuilderEdit&& Edit)
			{
				constexpr bool bMayMirror = true;
				(Owner->*GWorldBuilderAttack12AddEdit)(MoveTemp(Edit), bMayMirror);
			};
			Editor.GetMission().Begin(*Document, Catalog, Add);
			Editor.GetRoads().Begin(*Document, Add, [] {});
			Editor.GetFog().Begin(*Document, Add, [] {});
			Editor.GetLamps().Begin(*Document, [](const FVector2D&) { return 0.0; }, Add, [] {});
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

		/** Presses the mouse at the first place and moves over the others, without letting go. */
		void Pull(const EWorldBuilderTool Tool, const TArray<FVector2D>& Places)
		{
			Editor.GetSettings().Tool = Tool;
			Editor.PressPrimary(PointAt(Places[0]));
			for (const FVector2D& Place : Places)
			{
				Editor.HoldPrimary(PointAt(Place), FrameSeconds);
			}
		}

		void Drag(const EWorldBuilderTool Tool, const TArray<FVector2D>& Places)
		{
			Pull(Tool, Places);
			Editor.ReleasePrimary(PointAt(Places.Last()));
		}

		void PlaceThing(const FName Id, const TArray<FVector2D>& Places, const EWorldBuilderTool Tool = EWorldBuilderTool::Objects)
		{
			Editor.GetSettings().PlaceId = Id;
			Drag(Tool, Places);
			Editor.GetSettings().PlaceId = NAME_None;
		}

		/** Selects the object that was placed last, for the commands with a key or button. */
		void SelectLast()
		{
			Editor.GetSettings().Tool = EWorldBuilderTool::Objects;
			Editor.*GWorldBuilderAttack12Start = INDEX_NONE;
			(Editor.*GWorldBuilderAttack12Selection).Reset();
			if (not Document->Objects.IsEmpty())
			{
				(Editor.*GWorldBuilderAttack12Selection).Add(Document->Objects.Last().Key);
			}
		}

		void SelectLastStart()
		{
			Editor.GetSettings().Tool = EWorldBuilderTool::Starts;
			(Editor.*GWorldBuilderAttack12Selection).Reset();
			Editor.*GWorldBuilderAttack12Start = Document->Header.Starts.Num() - 1;
		}

		int32 GetLastPoint() const { return Document->Mission.Points.IsEmpty() ? INDEX_NONE : Document->Mission.Points.Last().Key; }
		int32 GetLastTrigger() const { return Document->Mission.Triggers.IsEmpty() ? INDEX_NONE : Document->Mission.Triggers.Last().Id; }

		void SelectLastGroup()
		{
			Mission.SelectGroup(Document->Mission.Groups.IsEmpty() ? INDEX_NONE : Document->Mission.Groups.Last().Key);
		}

		/** Selects the last action of the last trigger. */
		void SelectLastAction()
		{
			Triggers.SelectTrigger(GetLastTrigger());
			const FWorldBuilderTrigger* const Trigger = Triggers.GetTrigger();
			if (Trigger && not Trigger->Actions.IsEmpty())
			{
				Triggers.SelectStatement({ERole::Action, Trigger->Actions.Num() - 1});
			}
		}
	};

	/** The whole map at one moment. */
	struct FState
	{
		FWorldBuilderDocument Map;
		TArray<uint8> Bytes;
	};

	FState Take(FBench& Bench)
	{
		FState State;
		State.Map = Bench.Editor.CopyDocument();
		State.Bytes = State.Map.ToBytes();
		return State;
	}

	bool GetIsSameGround(const FWorldBuilderTerrainData& One, const FWorldBuilderTerrainData& Other)
	{
		bool bIsSame = One.GetHeights() == Other.GetHeights() && One.GetLayerCount() == Other.GetLayerCount();
		for (int32 Layer = 0; bIsSame && Layer < One.GetLayerCount(); ++Layer)
		{
			bIsSame = One.GetWeights(Layer) == Other.GetWeights(Layer);
		}
		return bIsSame;
	}

	/** @return The names of the parts that differ; empty when the two maps are the same file. */
	FString Compare(const FState& One, const FState& Other)
	{
		FString Different;
		const auto Note = [&Different](const bool bIsSame, const TCHAR* const Part)
		{
			Different += bIsSame ? FString() : FString(Part) + TEXT(" ");
		};
		Note(GetIsSameGround(One.Map.Terrain, Other.Map.Terrain), TEXT("ground"));
		Note(One.Map.Objects == Other.Map.Objects, TEXT("objects"));
		Note(One.Map.Header.Starts == Other.Map.Header.Starts, TEXT("starts"));
		Note(One.Map.Lighting == Other.Map.Lighting, TEXT("light"));
		Note(One.Map.LightFunction == Other.Map.LightFunction, TEXT("clouds"));
		Note(One.Map.Ambience == Other.Map.Ambience, TEXT("sounds"));
		Note(One.Map.Fog == Other.Map.Fog, TEXT("fog"));
		Note(One.Map.Mission.Points == Other.Map.Mission.Points, TEXT("points"));
		Note(One.Map.Mission.Groups == Other.Map.Mission.Groups, TEXT("forces"));
		Note(One.Map.Mission.Triggers == Other.Map.Mission.Triggers, TEXT("triggers"));
		Note(One.Map.Mission == Other.Map.Mission, TEXT("mission"));
		Note(not Different.IsEmpty() || One.Bytes == Other.Bytes, TEXT("file"));
		return Different.TrimEnd();
	}

	/** @return What the player sees that is not on the map, or nothing. */
	FString FindScreenFault(const FBench& Bench)
	{
		const int32 Shown = Bench.Stage.GetShownCount();
		int32 Missing = 0;
		for (const int32 Key : Bench.Editor.GetSelection())
		{
			Missing += Bench.Document->FindObject(Key) ? 0 : 1;
		}
		return Shown == Bench.Document->Objects.Num() && Missing == 0
			       ? FString()
			       : FString::Printf(TEXT("%d objects are shown and %d are on the map, %d selected ones do not exist"), Shown,
			                         Bench.Document->Objects.Num(), Missing);
	}

	struct FCommand
	{
		const TCHAR* Name;
		TFunction<void(FBench&)> Do;
	};
}

namespace WorldBuilderAttack12EditorPrivate
{
	// ------------------------------------------------------------------------- Every command, each of them one step of undo

	void AddObjectCommands(TArray<FCommand>& Commands)
	{
		using ETool = EWorldBuilderTool;
		Commands.Append({
			{TEXT("place a barrel"), [](FBench& B) { B.PlaceThing(BarrelId, {FVector2D(4000.0, 3000.0)}); }},
			{TEXT("place a tank"), [](FBench& B) { B.PlaceThing(TankId, {FVector2D(-7000.0, 5000.0)}, ETool::Units); }},
			{TEXT("owner"), [](FBench& B) { B.SelectLast(); B.Editor.SetSelectionOwner(EWorldBuilderOwner::Enemy); }},
			{TEXT("row of walls"), [](FBench& B)
				{ B.PlaceThing(WallId, {FVector2D(9000.0, -9000.0), FVector2D(9000.0, -8000.0), FVector2D(9000.0, -6000.0)}); }},
			{TEXT("scatter trees"), [](FBench& B)
				{
					B.Editor.GetSettings().bScatter = true;
					B.PlaceThing(TreeId, {FVector2D(12000.0, 8000.0), FVector2D(14000.0, 8000.0), FVector2D(16000.0, 9000.0)});
					B.Editor.GetSettings().bScatter = false;
				}},
			{TEXT("move an object"), [](FBench& B)
				{
					B.SelectLast();
					const FVector2D From = B.Document->Objects.IsEmpty() ? FVector2D::ZeroVector : B.Document->Objects.Last().Position;
					B.Drag(ETool::Objects, {From, From + FVector2D(-500.0, 300.0), From + FVector2D(-2500.0, 900.0)});
				}},
			{TEXT("turn"), [](FBench& B) { B.SelectLast(); B.Editor.RotateSelection(35.f); }},
			{TEXT("turn everything"), [](FBench& B) { B.SelectLast(); B.Editor.SelectAll(); B.Editor.RotateSelection(35.f); }},
			{TEXT("grow"), [](FBench& B) { B.SelectLast(); B.Editor.ScaleSelection(1.3f); }},
			{TEXT("lift"), [](FBench& B) { B.SelectLast(); B.Editor.LiftSelection(120.f); }},
			{TEXT("take the shape away"), [](FBench& B) { B.SelectLast(); B.Editor.ResetSelectionShape(); }},
			{TEXT("duplicate"), [](FBench& B) { B.SelectLast(); B.Editor.DuplicateSelection(); }},
			{TEXT("copy and paste"), [](FBench& B)
				{ B.SelectLast(); B.Editor.CopySelection(); B.Editor.Paste(FVector2D(-3000.0, -3000.0)); }},
			{TEXT("replace"), [](FBench& B) { B.SelectLast(); B.Editor.ReplaceSelection(WallId); }},
			{TEXT("replace by a tank"), [](FBench& B) { B.SelectLast(); B.Editor.ReplaceSelection(TankId); }},
			{TEXT("cut"), [](FBench& B) { B.SelectLast(); B.Editor.CutSelection(); }},
			{TEXT("delete"), [](FBench& B) { B.SelectLast(); B.Editor.DeleteSelection(); }},
			{TEXT("mirror once"), [](FBench& B) { (void)B.Editor.Mirror(); }}
		});
	}

	void AddGroundCommands(TArray<FCommand>& Commands)
	{
		using ETool = EWorldBuilderTool;
		const auto MakeStroke = [](const EWorldBuilderSculptMode Mode)
		{
			return [Mode](FBench& B)
			{
				constexpr float WideM = 70.f;
				B.Editor.GetSettings().RadiusM = WideM;
				B.Editor.GetSettings().SculptMode = Mode;
				B.Drag(ETool::Sculpt, {FVector2D(3000.0, 3000.0), FVector2D(6000.0, 5000.0), FVector2D(9000.0, 6000.0)});
			};
		};
		Commands.Append({
			{TEXT("raise the ground"), MakeStroke(EWorldBuilderSculptMode::Raise)},
			{TEXT("cliff"), MakeStroke(EWorldBuilderSculptMode::CliffUp)},
			{TEXT("smooth"), MakeStroke(EWorldBuilderSculptMode::Smooth)},
			{TEXT("ramp"), [](FBench& B)
				{
					B.Editor.GetSettings().SculptMode = EWorldBuilderSculptMode::Ramp;
					for (const FVector& End : {FVector(-9000.0, 0.0, 0.0), FVector(9000.0, 6000.0, 1500.0), FVector::ZeroVector})
					{
						FWorldBuilderPointer Pointer = FBench::PointAt(FVector2D(End));
						Pointer.Ground = End;
						B.Editor.GetSettings().Tool = ETool::Sculpt;
						B.Editor.PressPrimary(Pointer);
						B.Editor.ReleasePrimary(Pointer);
					}
				}},
			{TEXT("paint"), [](FBench& B)
				{
					B.Editor.GetSettings().PaintLayer = SecondLayer;
					B.Drag(ETool::Paint, {FVector2D(-3000.0, 3000.0), FVector2D(-6000.0, 5000.0)});
				}},
			{TEXT("bucket"), [](FBench& B)
				{
					B.Editor.GetSettings().PaintLayer = SecondLayer;
					B.Editor.GetSettings().bFillsArea = true;
					B.Drag(ETool::Paint, {FVector2D(-15000.0, -15000.0)});
					B.Editor.GetSettings().bFillsArea = false;
				}},
			{TEXT("fill the map"), [](FBench& B) { B.Editor.FillWithLayer(FirstLayer); }},
			{TEXT("paint steep ground"), [](FBench& B) { B.Editor.PaintSteepGround(SecondLayer, 0.f); }},
			{TEXT("flatten the map"), [](FBench& B) { B.Editor.FlattenAll(); }}
		});
	}

	void AddLightCommands(TArray<FCommand>& Commands)
	{
		using ETool = EWorldBuilderTool;
		Commands.Append({
			{TEXT("sun"), [](FBench& B)
				{ B.Editor.ChangeLighting([](FWorldBuilderLighting& Light) { Light.SunYaw += 20.f; }, bIsFinal); }},
			{TEXT("clouds"), [](FBench& B)
				{ B.Editor.SetLightFunction(WorldBuilderLightFunctions::Make(EWorldBuilderLightFunction::StormClouds), bIsFinal); }},
			{TEXT("clouds with layers"), [](FBench& B)
				{ B.Editor.SetLightFunction(WorldBuilderLightFunctions::Make(EWorldBuilderLightFunction::Masks), bIsFinal); }},
			{TEXT("sounds"), [](FBench& B)
				{
					const bool bHasDesert = B.Document->Ambience == EWorldBuilderAmbience::Desert;
					B.Editor.SetAmbience(bHasDesert ? EWorldBuilderAmbience::Horror : EWorldBuilderAmbience::Desert);
				}},
			{TEXT("fog"), [](FBench& B)
				{
					B.Editor.GetSettings().Tool = ETool::Light;
					B.Editor.SetIsPlacingFog(bIsOn);
					B.Drag(ETool::Light, {FVector2D(5000.0, -12000.0), FVector2D(6500.0, -13000.0), FVector2D(8000.0, -12500.0)});
				}},
			{TEXT("look of the fog"), [](FBench& B)
				{
					B.Editor.GetFog().Select(B.Document->Fog.IsEmpty() ? INDEX_NONE : B.Document->Fog.Last().Key);
					B.Editor.GetFog().SetLook(WorldBuilderFogs::MakeLook(EWorldBuilderFogKind::ThickFog), bIsFinal);
				}},
			{TEXT("turn the fog"), [](FBench& B)
				{
					B.Editor.GetSettings().Tool = ETool::Light;
					B.Editor.GetFog().Select(B.Document->Fog.IsEmpty() ? INDEX_NONE : B.Document->Fog.Last().Key);
					B.Editor.RotateSelection(40.f);
				}},
			{TEXT("duplicate the fog"), [](FBench& B)
				{
					B.Editor.GetSettings().Tool = ETool::Light;
					B.Editor.GetFog().Select(B.Document->Fog.IsEmpty() ? INDEX_NONE : B.Document->Fog.Last().Key);
					B.Editor.DuplicateSelection();
				}},
			{TEXT("delete the fog"), [](FBench& B)
				{
					B.Editor.GetSettings().Tool = ETool::Light;
					B.Editor.GetFog().Select(B.Document->Fog.IsEmpty() ? INDEX_NONE : B.Document->Fog.Last().Key);
					B.Editor.DeleteSelection();
				}}
		});
	}

	void AddStartCommands(TArray<FCommand>& Commands)
	{
		using ETool = EWorldBuilderTool;
		Commands.Append({
			{TEXT("place a start"), [](FBench& B) { B.Drag(ETool::Starts, {FVector2D(-15000.0, 1000.0), FVector2D(-14000.0, 4000.0)}); }},
			{TEXT("place another start"), [](FBench& B) { B.Drag(ETool::Starts, {FVector2D(15000.0, 11000.0)}); }},
			{TEXT("turn a start"), [](FBench& B) { B.SelectLastStart(); B.Editor.RotateSelection(45.f); }},
			{TEXT("swap the starts"), [](FBench& B) { B.Editor.SwapStarts(0, 1); }},
			{TEXT("delete a start"), [](FBench& B) { B.SelectLastStart(); B.Editor.DeleteSelection(); }}
		});
	}
}

namespace WorldBuilderAttack12EditorPrivate
{
	void ClickForce(FBench& Bench, const EWorldBuilderGroupType Type, const FVector2D& Place)
	{
		Bench.Mission.SelectGroup(INDEX_NONE);
		Bench.Mission.StartPlacing(Type);
		Bench.Drag(EWorldBuilderTool::Enemy, {Place});
	}

	void AddPointCommands(TArray<FCommand>& Commands)
	{
		using ETool = EWorldBuilderTool;
		using EShape = EWorldBuilderRegionShape;
		const auto MakePlacing = [](const EShape Shape, const FVector2D& Place)
		{
			return [Shape, Place](FBench& B) { B.Mission.SetPlacedShape(Shape); B.Drag(ETool::Points, {Place}); };
		};
		Commands.Append({
			{TEXT("place a point"), MakePlacing(EShape::None, FVector2D(2000.0, -5000.0))},
			{TEXT("place a region"), MakePlacing(EShape::Circle, FVector2D(-10000.0, -5000.0))},
			{TEXT("move a point"), [](FBench& B)
				{
					const FWorldBuilderPoint* const Point = B.Document->Mission.FindPoint(B.GetLastPoint());
					const FVector2D From = Point ? Point->Position : FVector2D::ZeroVector;
					B.Drag(ETool::Points, {From, From + FVector2D(800.0, 0.0), From + FVector2D(1600.0, 1200.0)});
				}},
			{TEXT("rename a point"), [](FBench& B)
				{ B.Mission.SelectPoint(B.GetLastPoint()); B.Mission.RenameSelectedPoint(TEXT("Bridge"), bIsFinal); }},
			{TEXT("make it a box"), [](FBench& B)
				{ B.Mission.SelectPoint(B.GetLastPoint()); B.Mission.SetSelectedShape(EShape::Box); }},
			{TEXT("size of a region"), [](FBench& B)
				{ B.Mission.SelectPoint(B.GetLastPoint()); B.Mission.SetSelectedSize(FVector2D(2400.0, 1700.0), bIsFinal); }},
			{TEXT("patrol at a point"), [](FBench& B) { B.Mission.PlaceGroupAtPoint(EWorldBuilderGroupType::Patrol, B.GetLastPoint()); }}
		});
	}

	void AddForceCommands(TArray<FCommand>& Commands)
	{
		using EType = EWorldBuilderGroupType;
		Commands.Append({
			{TEXT("place a guard"), [](FBench& B) { ClickForce(B, EType::Guard, FVector2D(6000.0, 9000.0)); }},
			{TEXT("place units of the player"), [](FBench& B) { ClickForce(B, EType::Own, FVector2D(6000.0, -2000.0)); }},
			{TEXT("place a wave"), [](FBench& B) { ClickForce(B, EType::AttackWave, FVector2D(-6000.0, 9000.0)); }},
			{TEXT("add a stop"), [](FBench& B) { B.SelectLastGroup(); B.Mission.AddStopAtPoint(B.GetLastPoint()); }},
			{TEXT("stop with a click"), [](FBench& B)
				{ B.SelectLastGroup(); B.Mission.StartRoute(); B.Drag(EWorldBuilderTool::Enemy, {FVector2D(500.0, 700.0)}); }},
			{TEXT("order of the stops"), [](FBench& B) { B.SelectLastGroup(); B.Mission.MoveStopUp(1); }},
			{TEXT("remove a stop"), [](FBench& B) { B.SelectLastGroup(); B.Mission.RemoveStop(0); }},
			{TEXT("place of a force"), [](FBench& B) { B.SelectLastGroup(); B.Mission.SetPlace(INDEX_NONE, B.GetLastPoint()); }},
			{TEXT("minutes of a force"), [](FBench& B)
				{
					B.SelectLastGroup();
					B.Mission.EditSelectedGroup(AnyLabel, [](FWorldBuilderGroup& Group) { Group.FirstMinutes += 3.f; });
				}},
			{TEXT("turn a force"), [](FBench& B) { B.SelectLastGroup(); B.Mission.RotateSelected(45.f); }},
			{TEXT("faction of the enemy"), [](FBench& B)
				{
					const bool bIsSoviet = B.Document->Mission.EnemyAI.Faction == EWorldBuilderEnemyFaction::Soviet;
					(void)B.Mission.SetEnemyFaction(bIsSoviet ? EWorldBuilderEnemyFaction::Breakthrough : EWorldBuilderEnemyFaction::Soviet);
				}},
			{TEXT("delete a force"), [](FBench& B) { B.SelectLastGroup(); B.Mission.DeleteSelectedGroup(); }},
			{TEXT("delete a point"), [](FBench& B) { B.Mission.SelectPoint(B.GetLastPoint()); B.Mission.DeleteSelectedPoint(); }}
		});
	}

	void AddObjectiveCommands(TArray<FCommand>& Commands)
	{
		using EGoal = EWorldBuilderObjectiveKind;
		const auto SelectLast = [](FBench& B) { B.Mission.SelectObjective(B.Document->Mission.Objectives.Num() - 1); };
		const auto MakeShot = [](const double X)
		{
			FWorldBuilderView View;
			View.Focus = FVector2D(X, 0.0);
			return View;
		};
		Commands.Append({
			{TEXT("add an objective"), [](FBench& B) { B.Mission.AddObjective(); }},
			{TEXT("objective to survive"), [=](FBench& B) { SelectLast(B); B.Mission.SetObjectiveKind(EGoal::Survive); }},
			{TEXT("minutes of an objective"), [=](FBench& B) { SelectLast(B); B.Mission.SetObjectiveMinutes(17.f, bIsFinal); }},
			{TEXT("objective by a trigger"), [=](FBench& B) { SelectLast(B); B.Mission.SetObjectiveKind(EGoal::ByTrigger); }},
			{TEXT("trigger of the objective"), [](FBench& B)
				{ (void)B.Triggers.AddObjectiveTrigger(B.Document->Mission.Objectives.Num() - 1); }},
			{TEXT("objective to destroy"), [=](FBench& B) { SelectLast(B); B.Mission.SetObjectiveKind(EGoal::Destroy); }},
			{TEXT("target of an objective"), [=](FBench& B)
				{
					const bool bHasForce = not B.Document->Mission.Groups.IsEmpty();
					SelectLast(B);
					B.Drag(EWorldBuilderTool::Objectives, {bHasForce ? B.Document->Mission.Groups[0].Position : FVector2D::ZeroVector});
				}},
			{TEXT("add a shot"), [=](FBench& B) { B.Mission.AddShot(MakeShot(1000.0)); }},
			{TEXT("add another shot"), [=](FBench& B) { B.Mission.AddShot(MakeShot(5000.0)); }},
			{TEXT("order of the shots"), [](FBench& B) { B.Mission.MoveShotUp(B.Document->Mission.Shots.Num() - 1); }},
			{TEXT("remove a shot"), [](FBench& B) { B.Mission.RemoveShot(0); }},
			{TEXT("remove an objective"), [](FBench& B)
				{
					if (not B.Document->Mission.Objectives.IsEmpty())
					{
						B.Mission.RemoveObjective(0);
					}
				}}
		});
	}
}

namespace WorldBuilderAttack12EditorPrivate
{
	void AddTriggerCommands(TArray<FCommand>& Commands)
	{
		const auto MakeLine = [](const EKind Kind)
		{
			return [Kind](FBench& B) { B.SelectLastAction(); (void)B.Triggers.AddStatement(Kind); };
		};
		Commands.Append({
			{TEXT("add a folder"), [](FBench& B) { (void)B.Triggers.AddFolder(); }},
			{TEXT("add a trigger"), [](FBench& B) { (void)B.Triggers.AddTrigger(); }},
			{TEXT("name of a trigger"), [](FBench& B)
				{ B.Triggers.SelectTrigger(B.GetLastTrigger()); B.Triggers.Rename(TEXT("Alarm at the bridge"), bIsFinal); }},
			{TEXT("switch a trigger off"), [](FBench& B) { B.Triggers.SelectTrigger(B.GetLastTrigger()); (void)B.Triggers.ToggleEnabled(); }},
			{TEXT("event"), MakeLine(EKind::UnitsEnter)},
			{TEXT("condition"), MakeLine(EKind::TimeIsAfter)},
			{TEXT("message"), MakeLine(EKind::ShowMessage)},
			{TEXT("if, then, else"), MakeLine(EKind::IfBlock)},
			{TEXT("give a resource"), MakeLine(EKind::GiveResource)},
			{TEXT("calculate a number"), [](FBench& B)
				{ B.SelectLastAction(); (void)B.Triggers.AddStep(EField::Amount, EKind::FixedNumber); }},
			{TEXT("take the step out"), [](FBench& B) { B.SelectLastAction(); (void)B.Triggers.RemoveStep(0); }},
			{TEXT("run a trigger"), MakeLine(EKind::RunTrigger)},
			{TEXT("new trigger for the line"), [](FBench& B) { B.SelectLastAction(); (void)B.Triggers.AddTriggerForLine(); }},
			{TEXT("set a variable"), MakeLine(EKind::SetVariable)},
			{TEXT("new variable for the line"), [](FBench& B) { B.SelectLastAction(); (void)B.Triggers.AddVariableForLine(); }},
			{TEXT("move a line up"), [](FBench& B) { B.SelectLastAction(); (void)B.Triggers.MoveSelected(-1); }},
			{TEXT("duplicate a line"), [](FBench& B) { B.SelectLastAction(); (void)B.Triggers.Duplicate(); }},
			{TEXT("cut a line"), [](FBench& B) { B.SelectLastAction(); (void)B.Triggers.Cut(); }},
			{TEXT("paste a line"), [](FBench& B) { B.SelectLastAction(); (void)B.Triggers.Paste(); }}
		});
	}

	void AddListCommands(TArray<FCommand>& Commands)
	{
		using ETemplate = EWorldBuilderTriggerTemplate;
		const auto SelectVariable = [](FBench& B)
		{
			const TArray<FWorldBuilderVariable>& Variables = B.Document->Mission.Variables;
			B.Triggers.SelectVariable(Variables.IsEmpty() ? INDEX_NONE : Variables.Last().Id);
		};
		const auto SelectFolder = [](FBench& B)
		{
			const TArray<FWorldBuilderTriggerFolder>& Folders = B.Document->Mission.TriggerFolders;
			B.Triggers.SelectFolder(Folders.IsEmpty() ? INDEX_NONE : Folders.Last().Id);
		};
		Commands.Append({
			{TEXT("ambush"), [](FBench& B) { (void)B.Triggers.AddTemplate(ETemplate::Ambush); }},
			{TEXT("template with an objective"), [](FBench& B) { (void)B.Triggers.AddTemplate(ETemplate::ExtraObjective); }},
			{TEXT("boss wave"), [](FBench& B) { (void)B.Triggers.AddTemplate(ETemplate::BossWave); }},
			{TEXT("duplicate a trigger"), [](FBench& B) { B.Triggers.SelectTrigger(B.GetLastTrigger()); (void)B.Triggers.Duplicate(); }},
			{TEXT("drag a trigger into a folder"), [](FBench& B)
				{
					const TArray<FWorldBuilderTriggerFolder>& Folders = B.Document->Mission.TriggerFolders;
					(void)B.Triggers.PlaceTrigger(B.GetLastTrigger(), Folders.IsEmpty() ? INDEX_NONE : Folders[0].Id, INDEX_NONE);
				}},
			{TEXT("add a variable"), [](FBench& B) { (void)B.Triggers.AddVariable(EWorldBuilderVariableType::Text); }},
			{TEXT("value of a variable"), [=](FBench& B) { SelectVariable(B); B.Triggers.SetVariableStartText(TEXT("Kolberg"), bIsFinal); }},
			{TEXT("name of a variable"), [=](FBench& B) { SelectVariable(B); B.Triggers.Rename(TEXT("Town"), bIsFinal); }},
			{TEXT("move a variable up"), [=](FBench& B) { SelectVariable(B); (void)B.Triggers.MoveSelected(-1); }},
			{TEXT("delete a variable"), [=](FBench& B) { SelectVariable(B); (void)B.Triggers.DeleteSelected(); }},
			{TEXT("cut a trigger"), [](FBench& B) { B.Triggers.SelectTrigger(B.GetLastTrigger()); (void)B.Triggers.Cut(); }},
			{TEXT("paste a trigger"), [](FBench& B) { (void)B.Triggers.Paste(); }},
			{TEXT("delete a trigger"), [](FBench& B) { B.Triggers.SelectTrigger(B.GetLastTrigger()); (void)B.Triggers.DeleteSelected(); }},
			{TEXT("delete a folder"), [=](FBench& B) { SelectFolder(B); (void)B.Triggers.DeleteSelected(); }}
		});
	}

	TArray<FCommand> GetMapCommands()
	{
		TArray<FCommand> Commands;
		AddStartCommands(Commands);
		AddGroundCommands(Commands);
		AddLightCommands(Commands);
		AddObjectCommands(Commands);
		return Commands;
	}

	TArray<FCommand> GetMissionCommands()
	{
		TArray<FCommand> Commands;
		AddPointCommands(Commands);
		// The last commands on forces delete some again; the objectives name them, so those come in between.
		TArray<FCommand> Forces;
		AddForceCommands(Forces);
		constexpr int32 Deleting = 2;
		Commands.Append(Forces.GetData(), Forces.Num() - Deleting);
		AddObjectiveCommands(Commands);
		Commands.Append(Forces.GetData() + Forces.Num() - Deleting, Deleting);
		return Commands;
	}

	TArray<FCommand> GetTriggerCommands()
	{
		TArray<FCommand> Commands;
		AddTriggerCommands(Commands);
		AddListCommands(Commands);
		return Commands;
	}

	TArray<FCommand> GetAllCommands()
	{
		TArray<FCommand> Commands = GetMapCommands();
		Commands.Append(GetMissionCommands());
		Commands.Append(GetTriggerCommands());
		return Commands;
	}

	/**
	 * @brief Does each command, takes it back with one Ctrl + Z and does it again with one Ctrl + Y; at the end takes back everything.
	 * @param Who For the messages.
	 * @param OutSilent The commands that changed nothing, so they were not tested.
	 */
	void CheckCommands(FAutomationTestBase& Test, FBench& Bench, const TArray<FCommand>& Commands, const FString& Who, TArray<FString>& OutSilent)
	{
		const FState Start = Take(Bench);
		FState Before = Start;
		const auto Check = [&](const TCHAR* const What, const TCHAR* const Name, const FState& Expected)
		{
			const FString Different = Compare(Expected, Take(Bench));
			const FString Fault = FindScreenFault(Bench);
			Test.TestTrue(FString::Printf(TEXT("%s: %s '%s' gives the map that was there, but different are: [%s] %s"), *Who, What, Name,
			                              *Different, *Fault), Different.IsEmpty() && Fault.IsEmpty());
		};
		for (const FCommand& Command : Commands)
		{
			Command.Do(Bench);
			FState After = Take(Bench);
			if (Compare(Before, After).IsEmpty())
			{
				OutSilent.Add(Command.Name);
				continue;
			}
			Bench.Editor.Undo();
			Check(TEXT("one undo of"), Command.Name, Before);
			Bench.Editor.Redo();
			Check(TEXT("one redo of"), Command.Name, After);
			Before = MoveTemp(After);
		}
		while (Bench.Editor.GetHistory().GetCanUndo())
		{
			Bench.Editor.Undo();
		}
		Check(TEXT("undo of everything, from"), TEXT("the first command"), Start);
		while (Bench.Editor.GetHistory().GetCanRedo())
		{
			Bench.Editor.Redo();
		}
		Check(TEXT("redo of everything, up to"), TEXT("the last command"), Before);
	}

	/** Without this the table could be of commands that do nothing here. */
	void CheckSilent(FAutomationTestBase& Test, const TArray<FCommand>& Commands, const TArray<FString>& Silent)
	{
		constexpr int32 LeastShare = 4;
		const FString List = FString::Join(Silent, TEXT(", "));
		Test.AddInfo(FString::Printf(TEXT("Commands that changed nothing here: [%s]"), *List));
		Test.TestTrue(FString::Printf(TEXT("At most a quarter of the %d commands changes nothing, but %d did: %s"), Commands.Num(),
		                              Silent.Num(), *List), Silent.Num() * LeastShare <= Commands.Num());
	}

	void CheckTable(FAutomationTestBase& Test, const TArray<FCommand>& Commands)
	{
		FBench Bench;
		TArray<FString> Silent;
		CheckCommands(Test, Bench, Commands, TEXT("No mirror"), Silent);
		CheckSilent(Test, Commands, Silent);
	}
}

// "Ctrl + Z takes back what you did on the map, one step at a time. Ctrl + Y does it again." The player does one thing with every tool for
// the ground, the light, the starts and the objects, and presses each of the two once.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12MapCommandsTest, "RTS.WorldBuilder.Attack12.EveryMapCommandIsOneStep",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12MapCommandsTest::RunTest(const FString&)
{
	WorldBuilderAttack12EditorPrivate::CheckTable(*this, WorldBuilderAttack12EditorPrivate::GetMapCommands());
	return true;
}

// The same with points, regions, forces, routes, objectives and shots. Several of these change more than one list of the mission.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12MissionCommandsTest, "RTS.WorldBuilder.Attack12.EveryMissionCommandIsOneStep",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12MissionCommandsTest::RunTest(const FString&)
{
	WorldBuilderAttack12EditorPrivate::CheckTable(*this, WorldBuilderAttack12EditorPrivate::GetMissionCommands());
	return true;
}

// The same with everything on the trigger screen, also the buttons that make a trigger, a variable or an objective by the way.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12TriggerCommandsTest, "RTS.WorldBuilder.Attack12.EveryTriggerCommandIsOneStep",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12TriggerCommandsTest::RunTest(const FString&)
{
	WorldBuilderAttack12EditorPrivate::CheckTable(*this, WorldBuilderAttack12EditorPrivate::GetTriggerCommands());
	return true;
}

namespace WorldBuilderAttack12EditorPrivate
{
	/** Switches mirroring on for everything that can be mirrored. */
	FText TurnMirrorOn(FBench& Bench, const EWorldBuilderMirrorWay Way)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(Bench.Document->Header.Type);
		Options.Way = Way;
		// A corner is a part of the map in all four ways.
		Options.Side = EWorldBuilderMirrorSide::SouthWest;
		Options.bStarts = true;
		Options.bForces = true;
		Bench.Editor.ChooseMirrorOptions(Options);
		return Bench.Editor.SetIsMirrorOn(bIsOn);
	}
}

// The player works with mirroring on, in each of the four ways. "One undo takes all of them back", also where the copies meet the
// thing itself, take over each other's place, or find no room.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12MirroredCommandsTest, "RTS.WorldBuilder.Attack12.EveryCommandWithMirrorOn",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12MirroredCommandsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	using EWay = EWorldBuilderMirrorWay;
	const TPair<EWay, const TCHAR*> Ways[] = {
		{EWay::Turn, TEXT("Half turn")}, {EWay::Flip, TEXT("Flip")}, {EWay::TurnFour, TEXT("Quarter turns")}, {EWay::FlipFour, TEXT("Two flips")}
	};
	for (const TPair<EWay, const TCHAR*>& Way : Ways)
	{
		FBench Bench;
		const FText Problem = TurnMirrorOn(Bench, Way.Key);
		TestTrue(FString::Printf(TEXT("%s: mirroring is on: %s"), Way.Value, *Problem.ToString()), Bench.Editor.GetIsMirrorOn());
		TArray<FString> Silent;
		CheckCommands(*this, Bench, GetAllCommands(), Way.Value, Silent);
	}
	return true;
}

namespace WorldBuilderAttack12EditorPrivate
{
	/** The editor beside a list of every state that the map had. */
	class FSession
	{
	public:
		FSession(FBench& Bench, const int32 Seed)
			: M_Bench(Bench)
			, M_Random(Seed)
			, M_Commands(GetAllCommands())
		{
			M_States.Add(Take(Bench));
		}

		/** @return What went wrong, or nothing. */
		FString DoOne()
		{
			constexpr int32 Sides = 10;
			constexpr int32 UndoBelow = 3;
			constexpr int32 RedoBelow = 5;
			const int32 Dice = M_Random.RandRange(0, Sides - 1);
			if (Dice >= RedoBelow)
			{
				return DoCommand();
			}
			const bool bIsUndo = Dice < UndoBelow;
			const int32 Wanted = FMath::Clamp(M_Position + (bIsUndo ? -1 : 1), 0, M_States.Num() - 1);
			bIsUndo ? M_Bench.Editor.Undo() : M_Bench.Editor.Redo();
			M_Position = Wanted;
			M_Done.Add(bIsUndo ? TEXT("UNDO") : TEXT("REDO"));
			return Describe(Compare(M_States[M_Position], Take(M_Bench)));
		}

	private:
		FString DoCommand()
		{
			const FCommand& Command = M_Commands[M_Random.RandRange(0, M_Commands.Num() - 1)];
			const bool bCouldRedo = M_Bench.Editor.GetHistory().GetCanRedo();
			Command.Do(M_Bench);
			M_Done.Add(Command.Name);
			FState Now = Take(M_Bench);
			if (Compare(M_States[M_Position], Now).IsEmpty())
			{
				const bool bKeepsRedo = M_Bench.Editor.GetHistory().GetCanRedo() == bCouldRedo;
				return Describe(bKeepsRedo ? FString() : TEXT("redo, which is gone though nothing changed"));
			}
			M_States.SetNum(M_Position + 1);
			M_States.Add(MoveTemp(Now));
			++M_Position;
			return Describe(M_Bench.Editor.GetHistory().GetCanRedo() ? TEXT("redo, which is still there after a new change") : FString());
		}

		FString Describe(const FString& Different) const
		{
			const FString Fault = Different.IsEmpty() ? FindScreenFault(M_Bench) : FString(TEXT("different: ")) + Different;
			constexpr int32 LastShown = 6;
			const int32 First = FMath::Max(0, M_Done.Num() - LastShown);
			const TArray<FString> Last(M_Done.GetData() + First, M_Done.Num() - First);
			return Fault.IsEmpty() ? FString()
				       : FString::Printf(TEXT("%s, after %d actions, the last ones: %s"), *Fault, M_Done.Num(), *FString::Join(Last, TEXT(" > ")));
		}

		FBench& M_Bench;
		FRandomStream M_Random;
		TArray<FCommand> M_Commands;
		TArray<FState> M_States;
		TArray<FString> M_Done;
		int32 M_Position = 0;
	};
}

// A player works with all tools through each other and goes back and forth with Ctrl + Z and Ctrl + Y. A list of all states of the map
// tells what each of them must bring back.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12SessionTest, "RTS.WorldBuilder.Attack12.RandomWorkWithAllTools",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12SessionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	constexpr int32 FirstSeed = 1200;
	constexpr int32 Players = 6;
	constexpr int32 Actions = 70;
	for (int32 Seed = FirstSeed; Seed < FirstSeed + Players; ++Seed)
	{
		FBench Bench;
		const bool bIsMirrored = Seed % 2 == 1;
		if (bIsMirrored)
		{
			(void)TurnMirrorOn(Bench, EWorldBuilderMirrorWay::Turn);
		}
		FSession Session(Bench, Seed);
		FString Fault;
		for (int32 Action = 0; Fault.IsEmpty() && Action < Actions; ++Action)
		{
			Fault = Session.DoOne();
		}
		TestTrue(FString::Printf(TEXT("Seed %d, mirror %s: %s"), Seed, bIsMirrored ? TEXT("on") : TEXT("off"), *Fault), Fault.IsEmpty());
	}
	return true;
}

// The player uses "Mirror once", then turns mirroring on: the map is already equal, so that is no step. Ctrl + Z takes back "Mirror the map"
// and the sides differ again. Mirroring still says that it is on, and from now on copies single changes on sides that are not equal.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12MirrorBelowTest, "RTS.WorldBuilder.Attack12.UndoBelowTheMirrorSwitch",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12MirrorBelowTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	for (const bool bMirrorsFirst : {false, true})
	{
		FBench Bench;
		FWorldBuilderMirrorOptions Options = Bench.Editor.GetMirrorOptions();
		Options.Side = EWorldBuilderMirrorSide::South;
		Bench.Editor.ChooseMirrorOptions(Options);
		Bench.PlaceThing(BarrelId, {FVector2D(-8000.0, 2000.0)});
		const FState Unequal = Take(Bench);
		if (bMirrorsFirst)
		{
			(void)Bench.Editor.Mirror();
		}
		(void)Bench.Editor.SetIsMirrorOn(bIsOn);
		const TCHAR* const Way = bMirrorsFirst ? TEXT("Mirror once, then mirroring on") : TEXT("Mirroring on");
		TestEqual(FString::Printf(TEXT("%s: barrels on the mirrored map"), Way), Bench.Document->Objects.Num(), 2);
		Bench.Editor.Undo();
		const FString Different = Compare(Unequal, Take(Bench));
		TestTrue(FString::Printf(TEXT("%s, undo: the sides differ again, as before; different: [%s]"), Way, *Different), Different.IsEmpty());
		TestFalse(FString::Printf(TEXT("%s, undo: mirroring is still on, with %d barrel on one side only"), Way,
		                          Bench.Document->Objects.Num()), Bench.Editor.GetIsMirrorOn());
	}
	return true;
}

namespace WorldBuilderAttack12EditorPrivate
{
	struct FStroke
	{
		const TCHAR* Name;
		EWorldBuilderTool Tool;
		TFunction<void(FBench&)> Prepare;
	};

	/** Everything that the player does by pressing the mouse, pulling and letting go. */
	TArray<FStroke> GetStrokes()
	{
		using ETool = EWorldBuilderTool;
		const auto MakePlacing = [](const FName Id) { return [Id](FBench& B) { B.Editor.GetSettings().PlaceId = Id; }; };
		const auto MakeShape = [](const EWorldBuilderRegionShape Shape) { return [Shape](FBench& B) { B.Mission.SetPlacedShape(Shape); }; };
		const auto WidenBrush = [](FBench& B)
		{
			constexpr float WideM = 70.f;
			B.Editor.GetSettings().RadiusM = WideM;
			B.Editor.GetSettings().PaintLayer = SecondLayer;
		};
		return {
			{TEXT("raising the ground"), ETool::Sculpt, WidenBrush},
			{TEXT("painting"), ETool::Paint, WidenBrush},
			{TEXT("a new barrel"), ETool::Objects, MakePlacing(BarrelId)},
			{TEXT("a row of walls"), ETool::Objects, MakePlacing(WallId)},
			{TEXT("a new start"), ETool::Starts, [](FBench&) {}},
			{TEXT("a new square of fog"), ETool::Light, [](FBench& B) { B.Editor.SetIsPlacingFog(bIsOn); }},
			{TEXT("a new point"), ETool::Points, MakeShape(EWorldBuilderRegionShape::None)},
			{TEXT("a new circle"), ETool::Points, MakeShape(EWorldBuilderRegionShape::Circle)},
			{TEXT("a new box"), ETool::Points, MakeShape(EWorldBuilderRegionShape::Box)},
			{TEXT("a new guard"), ETool::Enemy, [](FBench& B) { B.Mission.StartPlacing(EWorldBuilderGroupType::Guard); }}
		};
	}

	const TArray<FVector2D> StrokePlaces = {FVector2D(1000.0, 1000.0), FVector2D(2500.0, 1500.0), FVector2D(6000.0, 4000.0)};
}

// The player presses the mouse to place something, pulls it to where it must be and lets go: "letting go is one step for undo". With points
// and regions the press and the pull are two steps: the first Ctrl + Z only moves the new point to where the mouse was pressed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12OneDragTest, "RTS.WorldBuilder.Attack12.PressPullLetGoIsOneStep",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12OneDragTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	for (const FStroke& Stroke : GetStrokes())
	{
		FBench Bench;
		const FState Before = Take(Bench);
		Stroke.Prepare(Bench);
		Bench.Drag(Stroke.Tool, StrokePlaces);
		TestFalse(FString::Printf(TEXT("'%s' changes the map"), Stroke.Name), Compare(Before, Take(Bench)).IsEmpty());
		TestEqual(FString::Printf(TEXT("Steps of undo for '%s' in one pull"), Stroke.Name), Bench.Editor.GetHistory().GetUndoCount(), 1);
		Bench.Editor.Undo();
		const FString Different = Compare(Before, Take(Bench));
		TestTrue(FString::Printf(TEXT("One undo takes '%s' away; still different: [%s]"), Stroke.Name, *Different), Different.IsEmpty());
	}
	return true;
}

// A dialog opens, or the game saves by itself, while the mouse button is still down. The stroke ends there. What was done of it can be taken
// back, and the late release of the button adds nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12StopStrokeTest, "RTS.WorldBuilder.Attack12.StoppedStrokeCanBeUndone",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12StopStrokeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	for (const FStroke& Stroke : GetStrokes())
	{
		FBench Bench;
		const FState Before = Take(Bench);
		Stroke.Prepare(Bench);
		Bench.Pull(Stroke.Tool, StrokePlaces);
		const FState Pulled = Take(Bench);
		Bench.Editor.StopStroke();
		FString Different = Compare(Pulled, Take(Bench));
		TestTrue(FString::Printf(TEXT("'%s' stays as it was when it was stopped; different: [%s]"), Stroke.Name, *Different), Different.IsEmpty());
		const uint32 Revision = Bench.Editor.GetHistory().GetRevision();
		Bench.Editor.ReleasePrimary(FBench::PointAt(StrokePlaces[0]));
		TestTrue(FString::Printf(TEXT("'%s': the late release is no step"), Stroke.Name), Bench.Editor.GetHistory().GetRevision() == Revision);
		while (Bench.Editor.GetHistory().GetCanUndo())
		{
			Bench.Editor.Undo();
		}
		Different = Compare(Before, Take(Bench));
		TestTrue(FString::Printf(TEXT("'%s' can be taken back after it was stopped; still different: [%s]"), Stroke.Name, *Different),
		         Different.IsEmpty());
	}
	return true;
}

namespace WorldBuilderAttack12EditorPrivate
{
	/** What a player does without changing the map, while a barrel stands on it. */
	TArray<FCommand> GetIdleCommands(const FVector2D& Barrel)
	{
		using ETool = EWorldBuilderTool;
		return {
			{TEXT("click on a barrel"), [Barrel](FBench& B) { B.Drag(ETool::Objects, {Barrel}); }},
			{TEXT("pull a barrel away and back"), [Barrel](FBench& B)
				{ B.Drag(ETool::Objects, {Barrel, Barrel + FVector2D(3000.0, 0.0), Barrel}); }},
			{TEXT("click on empty ground"), [](FBench& B) { B.Drag(ETool::Enemy, {FVector2D(9000.0, 9000.0)}); }},
			{TEXT("start a row and press Escape"), [](FBench& B)
				{
					B.Editor.GetSettings().PlaceId = WallId;
					B.Pull(ETool::Objects, StrokePlaces);
					B.Editor.Cancel();
					B.Editor.ReleasePrimary(FBench::PointAt(StrokePlaces.Last()));
					B.Editor.GetSettings().PlaceId = NAME_None;
				}},
			{TEXT("the same sounds"), [](FBench& B) { B.Editor.SetAmbience(B.Document->Ambience); }},
			{TEXT("the same light"), [](FBench& B) { B.Editor.SetLighting(FWorldBuilderLighting(B.Document->Lighting), bIsFinal); }},
			{TEXT("move a slider and back"), [](FBench& B)
				{
					const FWorldBuilderLighting Old = B.Document->Lighting;
					B.Editor.ChangeLighting([](FWorldBuilderLighting& Light) { Light.SunYaw = 90.f; }, not bIsFinal);
					B.Editor.SetLighting(Old, bIsFinal);
				}},
			{TEXT("flatten a flat map"), [](FBench& B) { B.Editor.FlattenAll(); }},
			{TEXT("owner of a barrel"), [](FBench& B) { B.SelectLast(); B.Editor.SetSelectionOwner(EWorldBuilderOwner::Enemy); }},
			{TEXT("shape of a straight barrel"), [](FBench& B) { B.SelectLast(); B.Editor.ResetSelectionShape(); }},
			{TEXT("replace a barrel by a barrel"), [](FBench& B) { B.SelectLast(); B.Editor.ReplaceSelection(BarrelId); }},
			{TEXT("delete nothing"), [](FBench& B) { B.Editor.Cancel(); B.Editor.DeleteSelection(); }},
			{TEXT("swap a start with itself"), [](FBench& B) { B.Editor.SwapStarts(0, 0); }},
			{TEXT("paste a trigger that was never copied"), [](FBench& B) { (void)B.Triggers.Paste(); }},
			{TEXT("an edit of the mission that changes nothing"), [](FBench& B) { B.Mission.Edit(AnyLabel, [](FWorldBuilderMission&) {}); }}
		};
	}
}

// The player goes a few steps back to look at something, clicks around without changing anything, and wants to go forward again with
// Ctrl + Y. The work that was undone must still be there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12IdleTest, "RTS.WorldBuilder.Attack12.NothingChangedKeepsRedo",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12IdleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	const FVector2D Barrel(4000.0, 3000.0);
	for (const FCommand& Command : GetIdleCommands(Barrel))
	{
		FBench Bench;
		Bench.PlaceThing(BarrelId, {Barrel});
		const FState Undone = Take(Bench);
		Bench.PlaceThing(TankId, {FVector2D(-9000.0, -9000.0)}, EWorldBuilderTool::Units);
		const FState Done = Take(Bench);
		Bench.Editor.Undo();
		Command.Do(Bench);
		FString Different = Compare(Undone, Take(Bench));
		TestTrue(FString::Printf(TEXT("'%s' changes nothing; different: [%s]"), Command.Name, *Different), Different.IsEmpty());
		TestTrue(FString::Printf(TEXT("After '%s' redo is still offered"), Command.Name), Bench.Editor.GetHistory().GetCanRedo());
		Bench.Editor.Redo();
		Different = Compare(Done, Take(Bench));
		TestTrue(FString::Printf(TEXT("After '%s' redo brings the tank back; different: [%s]"), Command.Name, *Different), Different.IsEmpty());
	}
	return true;
}

// The player pulls a slider and presses Ctrl + Z before letting go of it. That takes back the slider, not the barrel from before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12SliderTest, "RTS.WorldBuilder.Attack12.UndoWhileASliderMoves",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12SliderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	const TArray<FCommand> Sliders = {
		{TEXT("sun"), [](FBench& B) { B.Editor.ChangeLighting([](FWorldBuilderLighting& Light) { Light.SunYaw += 10.f; }, not bIsFinal); }},
		{TEXT("clouds"), [](FBench& B)
			{ B.Editor.SetLightFunction(WorldBuilderLightFunctions::Make(EWorldBuilderLightFunction::StormClouds), not bIsFinal); }},
		{TEXT("width of the fog"), [](FBench& B)
			{ B.Editor.GetFog().ChangeSelected([](FWorldBuilderFog& Fog) { Fog.SizeCm.X += 700.0; }, not bIsFinal); }},
		{TEXT("size of a region"), [](FBench& B) { B.Mission.SetSelectedSize(FVector2D(2900.0), not bIsFinal); }}
	};
	for (const FCommand& Slider : Sliders)
	{
		FBench Bench;
		Bench.Editor.SetIsPlacingFog(bIsOn);
		Bench.Drag(EWorldBuilderTool::Light, {FVector2D(-5000.0, 0.0)});
		Bench.Mission.SetPlacedShape(EWorldBuilderRegionShape::Circle);
		Bench.Drag(EWorldBuilderTool::Points, {FVector2D(5000.0, 0.0)});
		Bench.Editor.GetFog().Select(Bench.Document->Fog.IsEmpty() ? INDEX_NONE : Bench.Document->Fog[0].Key);
		const FState Before = Take(Bench);
		Slider.Do(Bench);
		Slider.Do(Bench);
		const FState Pulled = Take(Bench);
		TestFalse(FString::Printf(TEXT("The slider '%s' does something"), Slider.Name), Compare(Before, Pulled).IsEmpty());
		Bench.Editor.Undo();
		FString Different = Compare(Before, Take(Bench));
		TestTrue(FString::Printf(TEXT("Undo takes back only the slider '%s'; different: [%s]"), Slider.Name, *Different), Different.IsEmpty());
		Bench.Editor.Redo();
		Different = Compare(Pulled, Take(Bench));
		TestTrue(FString::Printf(TEXT("Redo brings the slider '%s' back; different: [%s]"), Slider.Name, *Different), Different.IsEmpty());
	}
	return true;
}

// An evening of work with mirroring on is longer than the history. Old steps drop out, but never a half one: every undo gives a map that the
// player had, with both barrels or with neither.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12LongWorkTest, "RTS.WorldBuilder.Attack12.LongWorkDropsWholeSteps",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12LongWorkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	constexpr int32 Works = 230;
	constexpr int32 PerRow = 20;
	constexpr double StepCm = 700.0;
	FBench Bench;
	(void)TurnMirrorOn(Bench, EWorldBuilderMirrorWay::Turn);
	TArray<TArray<uint8>> States = {Take(Bench).Bytes};
	for (int32 Work = 0; Work < Works; ++Work)
	{
		Bench.PlaceThing(BarrelId, {FVector2D(1000.0 + Work / PerRow * StepCm, 1000.0 + Work % PerRow * StepCm)});
		States.Add(Take(Bench).Bytes);
	}
	const int32 Last = States.Num() - 1;
	int32 Undone = 0;
	int32 Wrong = 0;
	while (Bench.Editor.GetHistory().GetCanUndo() && Undone < Last)
	{
		Bench.Editor.Undo();
		++Undone;
		Wrong += Take(Bench).Bytes == States[Last - Undone] ? 0 : 1;
	}
	TestEqual(FString::Printf(TEXT("Undo steps of %d that gave a map which the player never had"), Undone), Wrong, 0);
	TestEqual(TEXT("Barrels left without their copy"), Bench.Document->Objects.Num() % 2, 0);
	for (int32 Redone = 0; Redone < Undone; ++Redone)
	{
		Bench.Editor.Redo();
	}
	TestTrue(FString::Printf(TEXT("%d times redo gives the newest map again, with %d of %d barrels"), Undone, Bench.Document->Objects.Num(),
	                         Works * 2), Take(Bench).Bytes == States[Last]);
	return true;
}

// A trigger shows a message and reveals the region "Harbour". The player adds a second line that reveals a region, presses "choose on the
// map", changes their mind and presses Ctrl + Z: the new line is gone. The map still waits for a click. A click on the region "Bridge" now
// goes into the line that took the place of the new one, so the old line reveals the bridge instead of the harbour.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12PickTest, "RTS.WorldBuilder.Attack12.PickOnTheMapAfterUndo",
	WorldBuilderAttack12EditorPrivate::Flags)

bool FWorldBuilderAttack12PickTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12EditorPrivate;
	const FVector2D BridgePlace(9000.0, 9000.0);
	FBench Bench;
	Bench.Mission.SetPlacedShape(EWorldBuilderRegionShape::Circle);
	Bench.Drag(EWorldBuilderTool::Points, {FVector2D(-9000.0, -9000.0)});
	const int32 Harbour = Bench.GetLastPoint();
	Bench.Drag(EWorldBuilderTool::Points, {BridgePlace});
	const int32 Bridge = Bench.GetLastPoint();
	(void)Bench.Triggers.AddTrigger();
	(void)Bench.Triggers.AddStatement(EKind::ShowMessage);
	(void)Bench.Triggers.AddStatement(EKind::RevealRegion);
	Bench.Triggers.EditStatement(AnyLabel, [Harbour](FWorldBuilderStatement& Line) { Line.SetKey(EField::Region, Harbour); });
	const FState Before = Take(Bench);

	Bench.Triggers.SelectStatement({ERole::Action, 0});
	TestTrue(TEXT("A line is added below the message"), Bench.Triggers.AddStatement(EKind::RevealRegion));
	Bench.Triggers.StartPick(EField::Region);
	Bench.Editor.Undo();
	FString Different = Compare(Before, Take(Bench));
	TestTrue(FString::Printf(TEXT("Undo takes the new line away; different: [%s]"), *Different), Different.IsEmpty());
	Bench.Drag(EWorldBuilderTool::Triggers, {BridgePlace});

	const FWorldBuilderTrigger& Trigger = Bench.Document->Mission.Triggers.Last();
	const int32 Revealed = Trigger.Actions.IsEmpty() ? INDEX_NONE : Trigger.Actions.Last().GetKey(EField::Region);
	TestEqual(FString::Printf(TEXT("Region of the old line (%d is the harbour, %d the bridge)"), Harbour, Bridge), Revealed, Harbour);
	Different = Compare(Before, Take(Bench));
	TestTrue(FString::Printf(TEXT("The click for a line that is gone changes nothing; different: [%s]"), *Different), Different.IsEmpty());
	return true;
}

#endif
