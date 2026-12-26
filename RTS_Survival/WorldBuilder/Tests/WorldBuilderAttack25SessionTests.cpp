// Copyright (C) Bas Blokzijl - All rights reserved.

// Long random work in the whole editor, with and without mirroring and on every kind of map. Undo and redo bring back exactly what was there, no
// two things get one key, everything stays on the map, and a saved map opens as the same map. There is no world; roads and lamps would make
// components, so those have a session of their own in WorldBuilderAttack25HistoryTests.cpp.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLightFunction.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

// UWorldBuilderEditor::Begin needs the landscape of a level; a test puts the parts in their places by itself.
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, GWorldBuilderAttack25Terrain, UWorldBuilderEditor, M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, GWorldBuilderAttack25Stage, UWorldBuilderEditor, M_Stage);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, GWorldBuilderAttack25Roads, UWorldBuilderEditor, M_RoadMeshes);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, GWorldBuilderAttack25Fog, UWorldBuilderEditor, M_FogSheets);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderLampLights>, GWorldBuilderAttack25Lamps, UWorldBuilderEditor, M_LampLights);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack25Catalog, UWorldBuilderEditor, M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, GWorldBuilderAttack25Document, UWorldBuilderEditor, M_Document);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSet<int32>, GWorldBuilderAttack25Selection, UWorldBuilderEditor, M_Selection);
UE_DEFINE_PRIVATE_MEMBER_PTR(int32, GWorldBuilderAttack25Start, UWorldBuilderEditor, M_SelectedStart);
UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), GWorldBuilderAttack25AddEdit, UWorldBuilderEditor, AddEdit);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack25TerrainScale, UWorldBuilderTerrain, M_LandscapeScale);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack25TerrainOrigin, UWorldBuilderTerrain, M_Origin);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack25RoadTerrain, AWorldBuilderRoadMeshes,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack25FogTerrain, AWorldBuilderFogSheets,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack25StageCatalog, AWorldBuilderObjectStage,
                             M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack25StageTerrain, AWorldBuilderObjectStage,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderModelLibrary>, GWorldBuilderAttack25StageModels, AWorldBuilderObjectStage,
                             M_Models);
UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<FName, FWorldBuilderObjectModel>), GWorldBuilderAttack25Models, UWorldBuilderModelLibrary,
                             M_Models);

namespace WorldBuilderAttack25SessionPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float FrameSeconds = 0.05f;
	constexpr bool bIsFinal = true;
	constexpr bool bIsOn = true;
	constexpr int32 SecondLayer = 1;
	const FName BarrelId(TEXT("WBAttack25_barrel"));
	const FName WallId(TEXT("WBAttack25_wall"));
	const FName TreeId(TEXT("WBAttack25_tree"));
	const FName TankId(TEXT("WBAttack25_tank"));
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
			, Document(FWorldBuilderDocument::MakeNew(TEXT("WBAttack25"), TEXT("WBAttack25_Land"), WorldBuilderLimits::SmallMapComponents))
			, Mission(Editor.GetMission())
			, Triggers(Editor.GetMission().GetTriggers())
		{
			constexpr int32 Quads = 16;
			const double Half = Document->Header.GetHalfExtentCm();
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass")), FName(TEXT("Rock"))});
			Terrain.*GWorldBuilderAttack25TerrainScale = FVector(Half * 2.0 / Quads, Half * 2.0 / Quads, 1.0);
			Terrain.*GWorldBuilderAttack25TerrainOrigin = FVector(-Half, -Half, 0.0);
			UWorldBuilderCatalog& Catalog = MakeCatalog();
			Editor.*GWorldBuilderAttack25Terrain = &Terrain;
			Editor.*GWorldBuilderAttack25Stage = &Stage;
			Editor.*GWorldBuilderAttack25Catalog = &Catalog;
			Editor.*GWorldBuilderAttack25Document = Document.ToSharedPtr();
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
				(Models.*GWorldBuilderAttack25Models).Add(Thing.Id, Model);
			}
			for (const bool bIsForPlayer : {false, true})
			{
				FWorldBuilderUnitEntry& Unit = Catalog.Units.AddDefaulted_GetRef();
				Unit.Id = bIsForPlayer ? FName(TEXT("WBAttack25_german")) : FName(TEXT("WBAttack25_soviet"));
				Unit.bIsForPlayer = bIsForPlayer;
			}
			Stage.*GWorldBuilderAttack25StageCatalog = &Catalog;
			Stage.*GWorldBuilderAttack25StageTerrain = &Terrain;
			Stage.*GWorldBuilderAttack25StageModels = &Models;
			return Catalog;
		}

		void MakeScreen() const
		{
			AWorldBuilderRoadMeshes* const Roads = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
			Roads->*GWorldBuilderAttack25RoadTerrain = &Terrain;
			// Without its material it shows no fog, so it makes no components.
			AWorldBuilderFogSheets* const Fog = NewObject<AWorldBuilderFogSheets>(GetTransientPackage());
			Fog->*GWorldBuilderAttack25FogTerrain = &Terrain;
			Editor.*GWorldBuilderAttack25Roads = Roads;
			Editor.*GWorldBuilderAttack25Fog = Fog;
			Editor.*GWorldBuilderAttack25Lamps = NewObject<AWorldBuilderLampLights>(GetTransientPackage());
		}

		/** As UWorldBuilderEditor::Begin does it. */
		void BeginTools(const UWorldBuilderCatalog& Catalog)
		{
			UWorldBuilderEditor* const Owner = &Editor;
			const auto Add = [Owner](FWorldBuilderEdit&& Edit)
			{
				constexpr bool bMayMirror = true;
				(Owner->*GWorldBuilderAttack25AddEdit)(MoveTemp(Edit), bMayMirror);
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
	};

	/** @return The whole map at one moment. The kind of map is no step of undo, so it does not count here. */
	FWorldBuilderDocument Take(const FBench& Bench)
	{
		FWorldBuilderDocument Map = Bench.Editor.CopyDocument();
		Map.Header.Type = EWorldBuilderMapType::Mission;
		return Map;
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

	/** @return The names of the parts that differ; empty when the two maps are the same. */
	FString Compare(const FWorldBuilderDocument& One, const FWorldBuilderDocument& Other)
	{
		FString Different;
		const auto Note = [&Different](const bool bIsSame, const TCHAR* const Part)
		{
			Different += bIsSame ? FString() : FString(Part) + TEXT(" ");
		};
		Note(GetIsSameGround(One.Terrain, Other.Terrain), TEXT("ground"));
		Note(One.Objects == Other.Objects, TEXT("objects"));
		Note(One.Header.Starts == Other.Header.Starts, TEXT("starts"));
		Note(One.Lighting == Other.Lighting, TEXT("light"));
		Note(One.LightFunction == Other.LightFunction, TEXT("clouds"));
		Note(One.Ambience == Other.Ambience, TEXT("sounds"));
		Note(One.Fog == Other.Fog, TEXT("fog"));
		Note(One.Mission.Points == Other.Mission.Points, TEXT("points"));
		Note(One.Mission.Groups == Other.Mission.Groups, TEXT("forces"));
		Note(One.Mission.Triggers == Other.Mission.Triggers, TEXT("triggers"));
		Note(One.Mission == Other.Mission, TEXT("mission"));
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
		EWorldBuilderTool Tool;
		TFunction<void(FBench&, const FRandomStream&)> Do;
	};
}

namespace WorldBuilderAttack25SessionPrivate
{
	using ETool = EWorldBuilderTool;

	// ------------------------------------------------------------------------------------------------ What a player chooses

	/** @return Any place on the map, now and then at its edge or in its middle, where the mirrors meet. */
	FVector2D AnyPlace(const FBench& Bench, const FRandomStream& Random)
	{
		constexpr double StepCm = 250.0;
		constexpr int32 OneIsSpecial = 8;
		const double Half = Bench.Document->Header.GetHalfExtentCm();
		const int32 Most = FMath::FloorToInt32(Half / StepCm);
		const FVector2D Place(Random.RandRange(-Most, Most) * StepCm, Random.RandRange(-Most, Most) * StepCm);
		if (Random.RandRange(1, OneIsSpecial) > 1)
		{
			return Place;
		}
		return Random.RandRange(0, 1) == 0 ? FVector2D(Half, Place.Y) : FVector2D(0.0, Place.Y);
	}

	template <typename ElementType>
	int32 AnyKey(const TArray<ElementType>& Things, const FRandomStream& Random)
	{
		return Things.IsEmpty() ? INDEX_NONE : Things[Random.RandRange(0, Things.Num() - 1)].Key;
	}

	void SelectSome(const FBench& Bench, const FRandomStream& Random)
	{
		constexpr int32 MostSelected = 5;
		TSet<int32>& Selection = Bench.Editor.*GWorldBuilderAttack25Selection;
		Selection.Reset();
		Bench.Editor.*GWorldBuilderAttack25Start = INDEX_NONE;
		Bench.Editor.GetSettings().Tool = ETool::Objects;
		for (int32 Left = Random.RandRange(1, MostSelected); Left > 0 && not Bench.Document->Objects.IsEmpty(); --Left)
		{
			Selection.Add(AnyKey(Bench.Document->Objects, Random));
		}
	}

	void SelectAnyStart(const FBench& Bench, const FRandomStream& Random)
	{
		const int32 Starts = Bench.Document->Header.Starts.Num();
		(Bench.Editor.*GWorldBuilderAttack25Selection).Reset();
		Bench.Editor.GetSettings().Tool = ETool::Starts;
		Bench.Editor.*GWorldBuilderAttack25Start = Starts > 0 ? Random.RandRange(0, Starts - 1) : INDEX_NONE;
	}

	void SelectAnyFog(const FBench& Bench, const FRandomStream& Random)
	{
		Bench.Editor.GetSettings().Tool = ETool::Light;
		Bench.Editor.GetFog().Select(AnyKey(Bench.Document->Fog, Random));
	}

	EWorldBuilderOwner AnyOwner(const FBench& Bench, const FRandomStream& Random)
	{
		const TConstArrayView<EWorldBuilderOwner> Owners = WorldBuilderOwners::Get(Bench.Document->Header.Type);
		return Owners[Random.RandRange(0, Owners.Num() - 1)];
	}

	FWorldBuilderMirrorOptions AnyMirror(const FBench& Bench, const FRandomStream& Random)
	{
		constexpr int32 Ways = 4;
		constexpr int32 Sides = 8;
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(Bench.Document->Header.Type);
		Options.Way = static_cast<EWorldBuilderMirrorWay>(Random.RandRange(0, Ways - 1));
		Options.Side = static_cast<EWorldBuilderMirrorSide>(Random.RandRange(0, Sides - 1));
		Options.bStarts = Random.RandRange(0, 1) == 0;
		Options.bForces = Random.RandRange(0, 1) == 0;
		Options.bClearRest = Random.RandRange(0, 1) == 0;
		return Options;
	}

	// --------------------------------------------------------------------------------------------------------- Commands

	void AddObjectCommands(TArray<FCommand>& Commands)
	{
		Commands.Append({
			{TEXT("place a barrel"), ETool::Objects, [](FBench& B, const FRandomStream& R) { B.PlaceThing(BarrelId, {AnyPlace(B, R)}); }},
			{TEXT("scatter trees"), ETool::Objects, [](FBench& B, const FRandomStream& R)
				{
					B.Editor.GetSettings().bScatter = true;
					B.PlaceThing(TreeId, {AnyPlace(B, R), AnyPlace(B, R)});
					B.Editor.GetSettings().bScatter = false;
				}},
			{TEXT("row of walls"), ETool::Objects, [](FBench& B, const FRandomStream& R)
				{
					const FVector2D From = AnyPlace(B, R);
					B.PlaceThing(WallId, {From, From * 0.95, From * 0.9});
				}},
			{TEXT("place a tank"), ETool::Units, [](FBench& B, const FRandomStream& R)
				{
					B.Editor.GetSettings().PlaceOwner = AnyOwner(B, R);
					B.PlaceThing(TankId, {AnyPlace(B, R)}, ETool::Units);
				}},
			{TEXT("move objects"), ETool::Objects, [](FBench& B, const FRandomStream& R)
				{
					SelectSome(B, R);
					const FWorldBuilderObject* const Held = B.Document->FindObject(AnyKey(B.Document->Objects, R));
					const FVector2D From = Held ? Held->Position : FVector2D::ZeroVector;
					B.Drag(ETool::Objects, {From, (From + AnyPlace(B, R)) * 0.5, AnyPlace(B, R)});
				}},
			{TEXT("turn objects"), ETool::Objects, [](FBench& B, const FRandomStream& R) { SelectSome(B, R); B.Editor.RotateSelection(35.f); }},
			{TEXT("grow objects"), ETool::Objects, [](FBench& B, const FRandomStream& R) { SelectSome(B, R); B.Editor.ScaleSelection(1.3f); }},
			{TEXT("lift objects"), ETool::Objects, [](FBench& B, const FRandomStream& R) { SelectSome(B, R); B.Editor.LiftSelection(120.f); }},
			{TEXT("duplicate objects"), ETool::Objects, [](FBench& B, const FRandomStream& R) { SelectSome(B, R); B.Editor.DuplicateSelection(); }},
			{TEXT("copy objects"), ETool::Objects, [](FBench& B, const FRandomStream& R) { SelectSome(B, R); B.Editor.CopySelection(); }},
			{TEXT("cut objects"), ETool::Objects, [](FBench& B, const FRandomStream& R) { SelectSome(B, R); B.Editor.CutSelection(); }},
			{TEXT("paste"), ETool::Objects, [](FBench& B, const FRandomStream& R)
				{ B.Editor.GetSettings().Tool = ETool::Objects; B.Editor.Paste(AnyPlace(B, R)); }},
			{TEXT("replace objects"), ETool::Objects, [](FBench& B, const FRandomStream& R)
				{ SelectSome(B, R); B.Editor.ReplaceSelection(R.RandRange(0, 1) == 0 ? WallId : TankId); }},
			{TEXT("owner of objects"), ETool::Objects, [](FBench& B, const FRandomStream& R)
				{ SelectSome(B, R); B.Editor.SetSelectionOwner(AnyOwner(B, R)); }},
			{TEXT("delete objects"), ETool::Objects, [](FBench& B, const FRandomStream& R) { SelectSome(B, R); B.Editor.DeleteSelection(); }}
		});
	}

	void AddMapCommands(TArray<FCommand>& Commands)
	{
		Commands.Append({
			{TEXT("raise the ground"), ETool::Sculpt, [](FBench& B, const FRandomStream& R)
				{
					B.Editor.GetSettings().RadiusM = 70.f;
					B.Editor.GetSettings().SculptMode = EWorldBuilderSculptMode::Raise;
					B.Drag(ETool::Sculpt, {AnyPlace(B, R)});
				}},
			{TEXT("paint"), ETool::Paint, [](FBench& B, const FRandomStream& R)
				{
					B.Editor.GetSettings().RadiusM = 70.f;
					B.Editor.GetSettings().PaintLayer = SecondLayer;
					B.Drag(ETool::Paint, {AnyPlace(B, R)});
				}},
			{TEXT("sun"), ETool::Light, [](FBench& B, const FRandomStream&)
				{ B.Editor.ChangeLighting([](FWorldBuilderLighting& Light) { Light.SunYaw += 20.f; }, bIsFinal); }},
			{TEXT("place or move a start"), ETool::Starts, [](FBench& B, const FRandomStream& R)
				{ B.Drag(ETool::Starts, {AnyPlace(B, R), AnyPlace(B, R)}); }},
			{TEXT("turn a start"), ETool::Starts, [](FBench& B, const FRandomStream& R) { SelectAnyStart(B, R); B.Editor.RotateSelection(45.f); }},
			{TEXT("delete a start"), ETool::Starts, [](FBench& B, const FRandomStream& R) { SelectAnyStart(B, R); B.Editor.DeleteSelection(); }},
			{TEXT("swap the starts"), ETool::Starts, [](FBench& B, const FRandomStream&) { B.Editor.SwapStarts(0, 1); }},
			{TEXT("place fog"), ETool::Light, [](FBench& B, const FRandomStream& R)
				{
					B.Editor.GetSettings().Tool = ETool::Light;
					B.Editor.SetIsPlacingFog(bIsOn);
					B.Drag(ETool::Light, {AnyPlace(B, R)});
				}},
			{TEXT("turn fog"), ETool::Light, [](FBench& B, const FRandomStream& R) { SelectAnyFog(B, R); B.Editor.RotateSelection(40.f); }},
			{TEXT("delete fog"), ETool::Light, [](FBench& B, const FRandomStream& R) { SelectAnyFog(B, R); B.Editor.DeleteSelection(); }}
		});
	}

	void AddMissionCommands(TArray<FCommand>& Commands)
	{
		using EType = EWorldBuilderGroupType;
		Commands.Append({
			{TEXT("place a point or region"), ETool::Points, [](FBench& B, const FRandomStream& R)
				{
					B.Mission.SetPlacedShape(R.RandRange(0, 1) == 0 ? EWorldBuilderRegionShape::None : EWorldBuilderRegionShape::Box);
					B.Drag(ETool::Points, {AnyPlace(B, R)});
				}},
			{TEXT("move a point"), ETool::Points, [](FBench& B, const FRandomStream& R)
				{
					const FWorldBuilderPoint* const Point = B.Document->Mission.FindPoint(AnyKey(B.Document->Mission.Points, R));
					const FVector2D From = Point ? Point->Position : FVector2D::ZeroVector;
					B.Drag(ETool::Points, {From, AnyPlace(B, R)});
				}},
			{TEXT("delete a point"), ETool::Points, [](FBench& B, const FRandomStream& R)
				{ B.Mission.SelectPoint(AnyKey(B.Document->Mission.Points, R)); B.Mission.DeleteSelectedPoint(); }},
			{TEXT("place a force"), ETool::Enemy, [](FBench& B, const FRandomStream& R)
				{
					const EType Types[] = {EType::Guard, EType::Patrol, EType::AttackWave, EType::Own};
					B.Mission.SelectGroup(INDEX_NONE);
					B.Mission.StartPlacing(Types[R.RandRange(0, UE_ARRAY_COUNT(Types) - 1)]);
					B.Drag(ETool::Enemy, {AnyPlace(B, R)});
				}},
			{TEXT("add a stop"), ETool::Enemy, [](FBench& B, const FRandomStream& R)
				{
					B.Mission.SelectGroup(AnyKey(B.Document->Mission.Groups, R));
					B.Mission.AddStopAtPoint(AnyKey(B.Document->Mission.Points, R));
				}},
			{TEXT("force at a point"), ETool::Enemy, [](FBench& B, const FRandomStream& R)
				{
					B.Mission.SelectGroup(AnyKey(B.Document->Mission.Groups, R));
					B.Mission.SetPlace(INDEX_NONE, AnyKey(B.Document->Mission.Points, R));
				}},
			{TEXT("delete a force"), ETool::Enemy, [](FBench& B, const FRandomStream& R)
				{ B.Mission.SelectGroup(AnyKey(B.Document->Mission.Groups, R)); B.Mission.DeleteSelectedGroup(); }}
		});
	}

	void AddGoalCommands(TArray<FCommand>& Commands)
	{
		Commands.Append({
			{TEXT("add an objective"), ETool::Objectives, [](FBench& B, const FRandomStream&) { B.Mission.AddObjective(); }},
			{TEXT("target of an objective"), ETool::Objectives, [](FBench& B, const FRandomStream& R)
				{
					const FWorldBuilderObject* const Object = B.Document->FindObject(AnyKey(B.Document->Objects, R));
					B.Mission.SelectObjective(B.Document->Mission.Objectives.Num() - 1);
					B.Mission.SetObjectiveKind(EWorldBuilderObjectiveKind::Destroy);
					B.Drag(ETool::Objectives, {Object ? Object->Position : FVector2D::ZeroVector});
				}},
			{TEXT("remove an objective"), ETool::Objectives, [](FBench& B, const FRandomStream&)
				{
					if (not B.Document->Mission.Objectives.IsEmpty())
					{
						B.Mission.RemoveObjective(0);
					}
				}},
			{TEXT("template"), ETool::Triggers, [](FBench& B, const FRandomStream& R)
				{
					const int32 Templates = static_cast<int32>(EWorldBuilderTriggerTemplate::Count);
					(void)B.Triggers.AddTemplate(static_cast<EWorldBuilderTriggerTemplate>(R.RandRange(0, Templates - 1)));
				}},
			{TEXT("trigger about an object"), ETool::Triggers, [](FBench& B, const FRandomStream& R)
				{
					const int32 Key = AnyKey(B.Document->Objects, R);
					(void)B.Triggers.AddTrigger();
					(void)B.Triggers.AddStatement(EKind::TargetDestroyed);
					B.Triggers.EditStatement(AnyLabel, [Key](FWorldBuilderStatement& Line) { Line.TargetKey = Key; });
				}},
			{TEXT("duplicate a trigger"), ETool::Triggers, [](FBench& B, const FRandomStream&) { (void)B.Triggers.Duplicate(); }},
			{TEXT("delete a trigger"), ETool::Triggers, [](FBench& B, const FRandomStream& R)
				{
					const TArray<FWorldBuilderTrigger>& All = B.Document->Mission.Triggers;
					B.Triggers.SelectTrigger(All.IsEmpty() ? INDEX_NONE : All[R.RandRange(0, All.Num() - 1)].Id);
					(void)B.Triggers.DeleteSelected();
				}}
		});
	}

	void AddMirrorCommands(TArray<FCommand>& Commands)
	{
		Commands.Append({
			{TEXT("MIRROR ONCE"), ETool::Map, [](FBench& B, const FRandomStream& R)
				{ B.Editor.ChooseMirrorOptions(AnyMirror(B, R)); (void)B.Editor.Mirror(); }},
			{TEXT("MIRROR ON"), ETool::Map, [](FBench& B, const FRandomStream& R)
				{ B.Editor.ChooseMirrorOptions(AnyMirror(B, R)); (void)B.Editor.SetIsMirrorOn(bIsOn); }},
			{TEXT("MIRROR OFF"), ETool::Map, [](FBench& B, const FRandomStream&) { (void)B.Editor.SetIsMirrorOn(not bIsOn); }}
		});
	}
}

namespace WorldBuilderAttack25SessionPrivate
{
	/** @return What is wrong with a map after any command, or nothing. */
	FString FindFault(const FWorldBuilderDocument& Map)
	{
		constexpr double SlackCm = 1.0;
		const double Edge = Map.Header.GetHalfExtentCm() + SlackCm;
		FString Fault;
		TSet<int32> Keys;
		const auto Look = [&](const auto& Things, const TCHAR* const What, const int32 Most)
		{
			for (const auto& Thing : Things)
			{
				bool bIsTwice = false;
				Keys.Add(Thing.Key, &bIsTwice);
				Fault += bIsTwice ? FString::Printf(TEXT("the key %d is used twice, by %s too; "), Thing.Key, What) : FString();
				Fault += Thing.Position.GetAbsMax() > Edge ? FString::Printf(TEXT("%s %d is beside the map; "), What, Thing.Key) : FString();
			}
			Fault += Things.Num() > Most ? FString::Printf(TEXT("there are %d %s; "), Things.Num(), What) : FString();
		};
		Look(Map.Objects, TEXT("objects"), WorldBuilderLimits::MaxPlaced);
		Look(Map.Mission.Points, TEXT("points"), WorldBuilderMissionLimits::MaxPoints);
		Look(Map.Mission.Groups, TEXT("forces"), WorldBuilderMissionLimits::MaxGroups);
		Look(Map.Fog, TEXT("fog"), WorldBuilderFogLimits::MaxSquares);
		Fault += Map.Header.Starts.Num() > WorldBuilderLimits::MaxStartPositions ? TEXT("there are too many starts; ") : TEXT("");
		for (int32 Index = 1; Index < Map.Objects.Num(); ++Index)
		{
			Fault += Map.Objects[Index - 1].Key >= Map.Objects[Index].Key ? TEXT("the objects are not in the order of their keys; ") : TEXT("");
		}
		FWorldBuilderMission Cleaned = Map.Mission;
		Cleaned.FollowPoints();
		return Fault + (Cleaned == Map.Mission ? TEXT("") : TEXT("a point that is gone is still named; "));
	}

	/** The editor beside a list of the maps that the player had, each with the number of edits that led to it. */
	class FSession
	{
	public:
		FSession(FBench& Bench, const int32 Seed, const TArray<FCommand>& Commands, const bool bChangesKind)
			: M_Bench(Bench)
			, M_Random(Seed)
			, M_Commands(Commands)
			, bM_ChangesKind(bChangesKind)
		{
			M_States.Add({Take(Bench), 0});
		}

		/** @return What went wrong, or nothing. */
		FString DoOne()
		{
			constexpr int32 Sides = 20;
			constexpr int32 UndoBelow = 4;
			constexpr int32 RedoBelow = 7;
			const int32 Dice = M_Random.RandRange(0, Sides - 1);
			if (Dice < RedoBelow)
			{
				return GoTo(M_Position + (Dice < UndoBelow ? -1 : 1));
			}
			if (Dice == RedoBelow && bM_ChangesKind)
			{
				const int32 Kinds = static_cast<int32>(EWorldBuilderMapType::Count);
				M_Bench.Editor.SetMapType(static_cast<EWorldBuilderMapType>(M_Random.RandRange(0, Kinds - 1)));
				M_Done.Add(TEXT("KIND OF MAP"));
				return Describe(Compare(M_States[M_Position].Map, Take(M_Bench)));
			}
			return DoCommand();
		}

		/** Back to the first map and forward to the last one. */
		FString GoAllTheWay()
		{
			const FString Back = GoTo(0);
			return Back.IsEmpty() ? GoTo(M_States.Num() - 1) : Back;
		}

	private:
		struct FMoment
		{
			FWorldBuilderDocument Map;
			int32 Edits = 0;
		};

		const FWorldBuilderHistory& GetHistory() const { return M_Bench.Editor.GetHistory(); }

		/** Presses undo or redo until the map of that moment must be there. */
		FString GoTo(const int32 Wanted)
		{
			const int32 Position = FMath::Clamp(Wanted, 0, M_States.Num() - 1);
			const int32 Edits = M_States[Position].Edits;
			while (GetHistory().GetCanUndo() && GetHistory().GetUndoCount() > Edits)
			{
				M_Bench.Editor.Undo();
			}
			while (GetHistory().GetCanRedo() && GetHistory().GetUndoCount() < Edits)
			{
				M_Bench.Editor.Redo();
			}
			M_Done.Add(Position < M_Position ? FString::Printf(TEXT("UNDO %d"), M_Position - Position)
				           : FString::Printf(TEXT("REDO %d"), Position - M_Position));
			M_Position = Position;
			return Describe(Compare(M_States[Position].Map, Take(M_Bench)));
		}

		FString DoCommand()
		{
			const TConstArrayView<ETool> Tools = WorldBuilderTools::Get(M_Bench.Document->Header.Type);
			const FCommand& Command = M_Commands[M_Random.RandRange(0, M_Commands.Num() - 1)];
			if (not Tools.Contains(Command.Tool))
			{
				return FString();
			}
			const uint32 Before = GetHistory().GetRevision();
			Command.Do(M_Bench, M_Random);
			M_Done.Add(Command.Name);
			// What a tool still holds becomes a step now, and not in the middle of the next undo.
			M_Bench.Editor.SyncDocument();
			FWorldBuilderDocument Now = Take(M_Bench);
			if (GetHistory().GetRevision() == Before)
			{
				const FString Different = Compare(M_States[M_Position].Map, Now);
				return Describe(Different.IsEmpty() ? FString() : Different + TEXT(" (changed without a step for undo)"));
			}
			M_States.SetNum(++M_Position);
			M_States.Add({MoveTemp(Now), GetHistory().GetUndoCount()});
			return Describe(FString());
		}

		FString Describe(const FString& Different) const
		{
			const FString Fault = (Different.IsEmpty() ? FString() : TEXT("different: ") + Different + TEXT("; ")) + FindFault(*M_Bench.Document)
				+ FindScreenFault(M_Bench);
			constexpr int32 LastShown = 6;
			const int32 First = FMath::Max(0, M_Done.Num() - LastShown);
			const TArray<FString> Last(M_Done.GetData() + First, M_Done.Num() - First);
			return Fault.IsEmpty() ? FString()
				       : FString::Printf(TEXT("%s, after %d actions, the last ones: %s"), *Fault, M_Done.Num(), *FString::Join(Last, TEXT(" > ")));
		}

		FBench& M_Bench;
		FRandomStream M_Random;
		const TArray<FCommand>& M_Commands;
		bool bM_ChangesKind = false;
		TArray<FMoment> M_States;
		TArray<FString> M_Done;
		int32 M_Position = 0;
	};
}

namespace WorldBuilderAttack25SessionPrivate
{
	/** @return The lines of the triggers that name something of the map that is not there. */
	int32 CountNamesOfNothing(FWorldBuilderDocument& Map)
	{
		int32 Count = 0;
		WorldBuilderTriggers::ForEachKey(Map.Mission, [&Map, &Count](const EField Field, int32& Key)
		{
			const bool bNamesThing = Key != INDEX_NONE && WorldBuilderFields::GetIsMapKey(Field) && not WorldBuilderFields::GetIsOfMatch(Field, Key);
			// A search whose region is gone finds nobody, and that has a mark of its own.
			const bool bIsThere = Key == WorldBuilderFields::LostRegion || Map.FindObject(Key) || Map.Mission.FindGroup(Key)
				|| Map.Mission.FindPoint(Key);
			Count += bNamesThing && not bIsThere ? 1 : 0;
		});
		for (const FWorldBuilderObjective& Objective : Map.Mission.Objectives)
		{
			for (const int32 Target : Objective.Targets)
			{
				Count += Map.FindObject(Target) || Map.Mission.FindGroup(Target) ? 0 : 1;
			}
		}
		return Count;
	}

	/** @return What is not the same in two lists of things with a place, without looking at their keys. */
	template <typename ElementType>
	FString ComparePlaces(const TArray<ElementType>& Saved, const TArray<ElementType>& Opened, const TCHAR* const What)
	{
		constexpr double SlackCm = 1.0;
		if (Saved.Num() != Opened.Num())
		{
			return FString::Printf(TEXT("%d %s became %d; "), Saved.Num(), What, Opened.Num());
		}
		for (int32 Index = 0; Index < Saved.Num(); ++Index)
		{
			if (not Saved[Index].Position.Equals(Opened[Index].Position, SlackCm))
			{
				return FString::Printf(TEXT("%s %d went from %s to %s; "), What, Index, *Saved[Index].Position.ToString(),
				                       *Opened[Index].Position.ToString());
			}
		}
		return FString();
	}

	/** Saves the map and opens it again. @return What went wrong, or nothing. */
	FString FindSaveFault(FBench& Bench)
	{
		FWorldBuilderDocument Map = Bench.Editor.CopyDocument();
		// The ground of the bench is a small one, and a file must have that of its size.
		const int32 Quads = Map.Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Map.Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Map.ToBytes(), Error);
		if (not Opened)
		{
			return FString::Printf(TEXT("the saved map does not open: %s"), *Error.ToString());
		}
		const TArray<uint8> Bytes = Opened->ToBytes();
		const TSharedPtr<FWorldBuilderDocument> Again = FWorldBuilderDocument::FromBytes(Bytes, Error);
		const int32 Nothing = CountNamesOfNothing(*Opened);
		FString Fault = ComparePlaces(Map.Objects, Opened->Objects, TEXT("objects"))
			+ ComparePlaces(Map.Header.Starts, Opened->Header.Starts, TEXT("starts"))
			+ ComparePlaces(Map.Mission.Points, Opened->Mission.Points, TEXT("points"))
			+ ComparePlaces(Map.Mission.Groups, Opened->Mission.Groups, TEXT("forces"))
			+ ComparePlaces(Map.Fog, Opened->Fog, TEXT("fog"));
		Fault += Map.Mission.Triggers.Num() == Opened->Mission.Triggers.Num() ? TEXT("") : TEXT("the number of triggers changed; ");
		Fault += Nothing == 0 ? FString() : FString::Printf(TEXT("%d names of things that are not on the opened map; "), Nothing);
		return Fault + (Again && Again->ToBytes() == Bytes ? TEXT("") : TEXT("saved once more it is another file; "));
	}

	/** Several players, each with a seed of their own: random work, undo of everything, redo of everything, save and open. */
	void PlaySessions(FAutomationTestBase& Test, const int32 FirstSeed, const TArray<FCommand>& Commands, const bool bChangesKind)
	{
		constexpr int32 Players = 5;
		// Below the 200 steps that the history keeps.
		constexpr int32 Actions = 190;
		constexpr int32 CheckEvery = 30;
		for (int32 Seed = FirstSeed; Seed < FirstSeed + Players; ++Seed)
		{
			FBench Bench;
			const UWorldBuilderCatalog& Catalog = *(Bench.Editor.*GWorldBuilderAttack25Catalog);
			FSession Session(Bench, Seed, Commands, bChangesKind);
			FString Fault;
			for (int32 Action = 0; Fault.IsEmpty() && Action < Actions; ++Action)
			{
				Fault = Session.DoOne();
				if (Action % CheckEvery == 0)
				{
					(void)WorldBuilderTriggerCheck::Find(*Bench.Document, Catalog);
				}
			}
			Fault = Fault.IsEmpty() ? Session.GoAllTheWay() : Fault;
			Fault = Fault.IsEmpty() ? FindSaveFault(Bench) : Fault;
			Test.TestTrue(FString::Printf(TEXT("Seed %d, %d objects, %d forces, %d triggers: %s"), Seed, Bench.Document->Objects.Num(),
			                              Bench.Document->Mission.Groups.Num(), Bench.Document->Mission.Triggers.Num(), *Fault), Fault.IsEmpty());
		}
	}

	TArray<FCommand> GetCommands(const bool bMirrors)
	{
		TArray<FCommand> Commands;
		AddObjectCommands(Commands);
		AddMapCommands(Commands);
		AddMissionCommands(Commands);
		AddGoalCommands(Commands);
		if (bMirrors)
		{
			AddMirrorCommands(Commands);
		}
		return Commands;
	}
}

/**
 * An hour of work on a mission with all tools through each other: selections of several things, copies at the edge of the map, points and forces
 * that are deleted while others name them. Undo of everything gives the first map, redo the last one, and that one can be saved and opened.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25WorkTest, "RTS.WorldBuilder.Attack25.LongWorkOnAMission",
	WorldBuilderAttack25SessionPrivate::Flags)

bool FWorldBuilderAttack25WorkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25SessionPrivate;
	constexpr int32 FirstSeed = 2500;
	constexpr bool bMirrors = true;
	constexpr bool bChangesKind = true;
	PlaySessions(*this, FirstSeed, GetCommands(not bMirrors), not bChangesKind);
	return true;
}

/**
 * The same, and now and then the player mirrors the map once, or switches mirroring on in any of its ways and off again. What the mirror adds and
 * takes away belongs to the step of the player, also when things stand on the seam or at the edge.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25MirrorWorkTest, "RTS.WorldBuilder.Attack25.LongWorkWithMirroring",
	WorldBuilderAttack25SessionPrivate::Flags)

bool FWorldBuilderAttack25MirrorWorkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25SessionPrivate;
	constexpr int32 FirstSeed = 2600;
	constexpr bool bMirrors = true;
	constexpr bool bChangesKind = true;
	PlaySessions(*this, FirstSeed, GetCommands(bMirrors), not bChangesKind);
	return true;
}

/**
 * The player changes their mind about the kind of map: a mission becomes a skirmish map and a mission again. That is no step of undo, so what was
 * done on the other kind of map has to go back and forth just the same.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25KindWorkTest, "RTS.WorldBuilder.Attack25.LongWorkOnEveryKindOfMap",
	WorldBuilderAttack25SessionPrivate::Flags)

bool FWorldBuilderAttack25KindWorkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25SessionPrivate;
	constexpr int32 FirstSeed = 2700;
	constexpr bool bMirrors = true;
	constexpr bool bChangesKind = true;
	PlaySessions(*this, FirstSeed, GetCommands(bMirrors), bChangesKind);
	return true;
}

#endif
