// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Materials/MaterialInterface.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderGuideLines.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack29TerrainPrivate
{
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainScale, UWorldBuilderTerrain, M_LandscapeScale);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainOrigin, UWorldBuilderTerrain, M_Origin);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, EditDocument, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, EditTerrain, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, EditStage, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, EditRoads, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, EditFog, UWorldBuilderEditor, M_FogSheets);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderLampLights>, EditLights, UWorldBuilderEditor, M_LampLights);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, RoadTerrain, AWorldBuilderRoadMeshes, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, StageTerrain, AWorldBuilderObjectStage, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, StageCatalog, AWorldBuilderObjectStage, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderModelLibrary>, StageModels, AWorldBuilderObjectStage, M_Models);
	UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<FName, FWorldBuilderObjectModel>), CachedModels, UWorldBuilderModelLibrary, M_Models);
	UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<int32, FWorldBuilderObjectView>), StageViews, AWorldBuilderObjectStage, M_Views);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(const FWorldBuilderPointer&) const), DrawRampGuide, UWorldBuilderEditor, DrawRamp);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TArray<FTransform>, GuideTransforms, UWorldBuilderGuideLines, M_LineTransforms);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 PatchQuads = 48;
	constexpr float QuadCm = 100.f;
	constexpr float FlatCm = 0.f;
	const FIntPoint PatchSize(PatchQuads, PatchQuads);
	const FName GroundLayer(TEXT("Ground"));

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Attack29 Terrain"), TEXT("Highlands"), WorldBuilderLimits::SmallMapComponents);
	}

	UWorldBuilderTerrain& MakePatch(const TArray<FName>& Layers)
	{
		UWorldBuilderTerrain& Terrain = *NewObject<UWorldBuilderTerrain>();
		Terrain.GetMutableData().Initialise(PatchSize, Layers);
		Terrain.*TerrainScale = FVector(QuadCm, QuadCm, 1.0);
		Terrain.*TerrainOrigin = FVector::ZeroVector;
		return Terrain;
	}

	/** The in-memory parts of Begin needed to apply one real stroke and maintain the preview's transforms. */
	UWorldBuilderEditor& MakeSculptEditor(const TSharedRef<FWorldBuilderDocument>& Map, UWorldBuilderTerrain& Terrain,
	                                     AWorldBuilderObjectStage& Stage)
	{
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>();
		Editor.*EditDocument = Map.ToSharedPtr();
		Editor.*EditTerrain = &Terrain;
		Editor.*EditStage = &Stage;
		AWorldBuilderRoadMeshes* const Roads = NewObject<AWorldBuilderRoadMeshes>();
		Roads->*RoadTerrain = &Terrain;
		Editor.*EditRoads = Roads;
		Editor.*EditFog = NewObject<AWorldBuilderFogSheets>();
		AWorldBuilderLampLights* const Lights = NewObject<AWorldBuilderLampLights>();
		Lights->Init(Terrain);
		Editor.*EditLights = Lights;
		return Editor;
	}

	AWorldBuilderObjectStage& MakeStage(const UWorldBuilderTerrain& Terrain, const UWorldBuilderCatalog& Catalog, const FName ObjectId)
	{
		AWorldBuilderObjectStage& Stage = *NewObject<AWorldBuilderObjectStage>();
		Stage.*StageTerrain = &Terrain;
		Stage.*StageCatalog = &Catalog;
		UWorldBuilderModelLibrary* const Models = NewObject<UWorldBuilderModelLibrary>(&Stage);
		(Models->*CachedModels).Add(ObjectId, FWorldBuilderObjectModel());
		Stage.*StageModels = Models;
		return Stage;
	}

	void RaiseGround(UWorldBuilderEditor& Editor, const FVector& Place)
	{
		constexpr float RadiusM = 2.f;
		constexpr float FullStrength = 1.f;
		constexpr float HardEdge = 0.f;
		constexpr float FrameSeconds = 1.f / 30.f;
		FWorldBuilderToolSettings& Settings = Editor.GetSettings();
		Settings.Tool = EWorldBuilderTool::Sculpt;
		Settings.SculptMode = EWorldBuilderSculptMode::Raise;
		Settings.RadiusM = RadiusM;
		Settings.Strength = FullStrength;
		Settings.Falloff = HardEdge;
		FWorldBuilderPointer Pointer;
		Pointer.Ground = Place;
		Pointer.bIsOnGround = true;
		Editor.PressPrimary(Pointer);
		Editor.HoldPrimary(Pointer, FrameSeconds);
		Editor.ReleasePrimary(Pointer);
	}

	void SetRampEnd(UWorldBuilderEditor& Editor, const FVector& Place)
	{
		FWorldBuilderPointer Pointer;
		Pointer.Ground = Place;
		Pointer.bIsOnGround = true;
		Editor.PressPrimary(Pointer);
		Editor.ReleasePrimary(Pointer);
	}

	TOptional<double> ReadRampGuide(UWorldBuilderEditor& Editor, AWorldBuilderObjectStage& Stage, const FVector2D& Middle)
	{
		Stage.ClearLines();
		(Editor.*DrawRampGuide)(FWorldBuilderPointer());
		const UWorldBuilderGuideLines& Lines = *CastChecked<UWorldBuilderGuideLines>(Stage.GetLines());
		const FTransform* const Guide = (Lines.*GuideTransforms).FindByPredicate([&Middle](const FTransform& Line)
		{
			return FVector2D(Line.GetLocation()).Equals(Middle);
		});
		return Guide ? TOptional<double>(Guide->GetLocation().Z) : TOptional<double>();
	}

	void AddLampAction(FWorldBuilderShownActions& Actions, FWorldBuilderMission& Mission, const FWorldBuilderStatement& Statement,
	                   const double Seconds)
	{
		const int32 Trigger = Mission.Triggers.AddDefaulted();
		Mission.Triggers[Trigger].Actions.Add(Statement);
		const int32 Action = FWorldBuilderTrigger::GetActionNumber(EWorldBuilderTriggerPart::Main, 0);
		Actions.Add(Trigger, Action, WorldBuilderTriggerEffects::GetStaysVisible(Statement.Kind), Seconds, {}, {}, {},
		            WorldBuilderTriggerEffects::GetTopic(Statement));
	}

	bool ReadGateLight(const FWorldBuilderShownActions& Actions, const FWorldBuilderMission& Mission, const int32 GateRegion)
	{
		constexpr bool bHasHostState = true;
		FWorldBuilderShownReader Reader;
		bool bIsOn = false;
		Reader.Read(Actions.GetAll(), bHasHostState, [&](const FWorldBuilderShownAction& Shown, const bool bIsOld)
		{
			const FWorldBuilderStatement* const Action = Mission.Triggers[Shown.Trigger].FindAction(Shown.Action);
			if (Action && Action->PointKey == GateRegion && (not bIsOld || WorldBuilderTriggerEffects::GetStaysVisible(Action->Kind)))
			{
				bIsOn = Action->Kind == EWorldBuilderStatementKind::TurnLightsOn;
			}
		});
		return bIsOn;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29TerrainRampGuideFollowsUndoTest,
	"RTS.WorldBuilder.Attack29.TerrainRampGuideFollowsUndo", WorldBuilderAttack29TerrainPrivate::Flags)

bool FWorldBuilderAttack29TerrainRampGuideFollowsUndoTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29TerrainPrivate;
	constexpr double GuideToleranceCm = 0.1;
	const FVector Foot(1200.0, 1200.0, FlatCm);
	const FVector End(2400.0, 1200.0, FlatCm);
	const FVector2D Middle((Foot + End) * 0.5);
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderTerrain& Terrain = MakePatch({GroundLayer});
	AWorldBuilderObjectStage& Stage = *NewObject<AWorldBuilderObjectStage>();
	Stage.*StageTerrain = &Terrain;
	Stage.*StageCatalog = NewObject<UWorldBuilderCatalog>();
	UWorldBuilderEditor& Editor = MakeSculptEditor(Map, Terrain, Stage);
	RaiseGround(Editor, End);
	const float RaisedCm = Terrain.GetGroundZ(End);
	Editor.GetSettings().SculptMode = EWorldBuilderSculptMode::Ramp;
	Editor.ApplySettings();
	SetRampEnd(Editor, Foot);
	SetRampEnd(Editor, FVector(FVector2D(End), RaisedCm));
	const TOptional<double> Before = ReadRampGuide(Editor, Stage, Middle);
	TestTrue(TEXT("The pending ramp guide climbs to the recently raised endpoint"), Before.Get(FlatCm) > GuideToleranceCm);

	Editor.Undo();
	TestEqual(TEXT("Undo returns the endpoint to flat ground"), Terrain.GetGroundZ(End), FlatCm);
	const TOptional<double> After = ReadRampGuide(Editor, Stage, Middle);
	TestTrue(TEXT("A pending ramp guide still shown after undo meets the restored ground"),
		FMath::IsNearlyZero(After.Get(FlatCm), GuideToleranceCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29TerrainSculptUpdatesDecalSlopeTest,
	"RTS.WorldBuilder.Attack29.TerrainSculptUpdatesDecalSlope", WorldBuilderAttack29TerrainPrivate::Flags)

bool FWorldBuilderAttack29TerrainSculptUpdatesDecalSlopeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29TerrainPrivate;
	constexpr double DecalWidthCm = 500.0;
	constexpr double TiltTolerance = 0.001;
	const FVector2D DecalPosition(950.0, 1200.0);
	const FVector BrushPosition(1200.0, 1200.0, FlatCm);
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderTerrain& Terrain = MakePatch({GroundLayer});
	UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>();
	FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
	Entry.Id = TEXT("RainPuddle");
	Entry.Category = EWorldBuilderCategory::DecalsGround;
	Entry.bAlignToSlope = true;
	Entry.Doodad.DecalSizeCm = FVector2D(DecalWidthCm, DecalWidthCm);
	Entry.Doodad.DecalMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Test/Puddle.Puddle")));
	FWorldBuilderObject Decal;
	Decal.CatalogId = Entry.Id;
	Decal.Position = DecalPosition;
	Decal.Key = Map->TakeKey();
	(void)Map->AddObject(Decal);
	AWorldBuilderObjectStage& Stage = MakeStage(Terrain, Catalog, Entry.Id);
	Stage.SyncAll(*Map);
	UWorldBuilderEditor& Editor = MakeSculptEditor(Map, Terrain, Stage);
	RaiseGround(Editor, BrushPosition);
	const FQuat MatchTilt = WorldBuilderPlacement::GetObjectTransform(Terrain, Entry, Decal).GetRotation();
	TestFalse(TEXT("Raising the ground under one side changes the puddle's slope in a fresh placement"),
		MatchTilt.Equals(FQuat::Identity, TiltTolerance));
	const FWorldBuilderObjectView* const Preview = (Stage.*StageViews).Find(Decal.Key);
	TestTrue(TEXT("The existing puddle preview tilts with the changed ground just as it does in the match"),
		Preview && Preview->Transform.GetRotation().Equals(MatchTilt, TiltTolerance));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29TerrainLateGuestKeepsLampStateTest,
	"RTS.WorldBuilder.Attack29.TerrainLateGuestKeepsLampState", WorldBuilderAttack29TerrainPrivate::Flags)

bool FWorldBuilderAttack29TerrainLateGuestKeepsLampStateTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29TerrainPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Header.Type = EWorldBuilderMapType::Coop;
	const int32 GateRegion = Map->TakeKey();
	const int32 YardRegion = Map->TakeKey();
	const FVector2D OutsideGate(10000.0, 0.0);
	FWorldBuilderPoint& Gate = Map->Mission.Points.AddDefaulted_GetRef();
	Gate.Key = GateRegion;
	Gate.Shape = EWorldBuilderRegionShape::Circle;
	FWorldBuilderPoint Yard = Gate;
	Yard.Key = YardRegion;
	Yard.Position = OutsideGate;
	Map->Mission.Points.Add(Yard);

	FWorldBuilderStatement LightGate;
	LightGate.Kind = EWorldBuilderStatementKind::TurnLightsOn;
	LightGate.PointKey = GateRegion;
	FWorldBuilderStatement DarkenYard;
	DarkenYard.Kind = EWorldBuilderStatementKind::TurnLightsOff;
	DarkenYard.PointKey = YardRegion;
	FWorldBuilderShownActions Actions;
	AddLampAction(Actions, Map->Mission, LightGate, 0.0);
	TestTrue(TEXT("The first snapshot tells the player that the gate light has turned on"), ReadGateLight(Actions, Map->Mission, GateRegion));
	// Later triggers all operate on the yard. They have no effect on the gate light.
	for (int32 Second = 1; Second <= FWorldBuilderShownActions::MaxActions; ++Second)
	{
		AddLampAction(Actions, Map->Mission, DarkenYard, static_cast<double>(Second));
	}
	TestTrue(TEXT("A late guest also learns that the gate light is on after many changes to another region"),
		ReadGateLight(Actions, Map->Mission, GateRegion));
	return true;
}

#endif
