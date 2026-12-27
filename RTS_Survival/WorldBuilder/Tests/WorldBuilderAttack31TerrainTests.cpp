// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/ExponentialHeightFogComponent.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack31TerrainPrivate
{
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, EditDocument, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, EditTerrain, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, EditStage, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, EditRoads, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, EditFog, UWorldBuilderEditor, M_FogSheets);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderLampLights>, EditLamps, UWorldBuilderEditor, M_LampLights);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FWorldBuilderDefaultLight, EditDefaultLight, UWorldBuilderEditor, M_DefaultLight);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, RoadsTerrain, AWorldBuilderRoadMeshes, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainScale, UWorldBuilderTerrain, M_LandscapeScale);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float QuadCm = 100.f;
	constexpr int32 RockLayer = 1;
	constexpr uint8 NoPaint = 0;
	constexpr double EyeAboveGroundCm = 5000.0;
	constexpr bool bIsFinal = true;

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Attack31 Terrain"), TEXT("Highlands"), WorldBuilderLimits::SmallMapComponents);
	}

	/** In-memory stand-ins for the parts of Begin needed by strokes, lighting and history. */
	struct FBench
	{
		const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>();
		UWorldBuilderTerrain& Terrain = *NewObject<UWorldBuilderTerrain>();

		explicit FBench(const int32 Quads)
		{
			Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {TEXT("Grass"), TEXT("Rock")});
			Terrain.*TerrainScale = FVector(QuadCm, QuadCm, 1.0);
			AWorldBuilderRoadMeshes* const Roads = NewObject<AWorldBuilderRoadMeshes>();
			Roads->*RoadsTerrain = &Terrain;
			Editor.*EditDocument = Document.ToSharedPtr();
			Editor.*EditTerrain = &Terrain;
			Editor.*EditStage = NewObject<AWorldBuilderObjectStage>();
			Editor.*EditRoads = Roads;
			Editor.*EditFog = NewObject<AWorldBuilderFogSheets>();
			Editor.*EditLamps = NewObject<AWorldBuilderLampLights>();
		}

		FWorldBuilderPointer PointAt(const FIntPoint& Vertex) const
		{
			FWorldBuilderPointer Pointer;
			Pointer.bIsOnGround = true;
			Pointer.Ground = Terrain.VertexToWorld(FVector2D(Vertex));
			Pointer.RayStart = Pointer.Ground + FVector::UpVector * EyeAboveGroundCm;
			Pointer.RayDirection = FVector::DownVector;
			return Pointer;
		}

		void DragInOneFrame(const FIntPoint& First, const FIntPoint& Last)
		{
			constexpr float FrameSeconds = 0.1f;
			const FWorldBuilderPointer Start = PointAt(First);
			const FWorldBuilderPointer End = PointAt(Last);
			Editor.PressPrimary(Start);
			Editor.HoldPrimary(Start, FrameSeconds);
			Editor.HoldPrimary(End, FrameSeconds);
			Editor.ReleasePrimary(End);
		}
	};

	FWorldBuilderLampMouse LampMouse(const FVector2D& Ground, const double CameraDistanceCm)
	{
		constexpr double CameraPitch = -88.0;
		constexpr double CameraYaw = 90.0;
		const FVector Direction = FRotator(CameraPitch, CameraYaw, 0.0).Vector();
		return {FVector(Ground, 0.0) - Direction * CameraDistanceCm, Direction, Ground};
	}

	TOptional<FWorldBuilderLamp> DragAimRing(const FVector2D& Foot, const FVector2D& Target, const double CameraDistanceCm)
	{
		constexpr bool bPlacesMore = false;
		constexpr float SteepTilt = 80.f;
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		FWorldBuilderLampEditor Lamps;
		Lamps.Begin(*Map, [](const FVector2D&) { return 0.0; }, [](FWorldBuilderEdit&&) {}, [] {});
		Lamps.StartPlacing(EWorldBuilderLampKind::Searchlight);
		(void)Lamps.Press(LampMouse(Foot, CameraDistanceCm), bPlacesMore);
		Lamps.Release();
		if (not Lamps.GetSelected())
		{
			return {};
		}
		Lamps.ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.Look.Tilt = SteepTilt; }, bIsFinal);
		const FVector2D Ring = WorldBuilderLamps::GetAim(Lamps.GetShown());
		(void)Lamps.Press(LampMouse(Ring, CameraDistanceCm), bPlacesMore);
		Lamps.Hold(Target);
		Lamps.Release();
		const FWorldBuilderLamp* const Selected = Lamps.GetSelected();
		return Selected ? TOptional<FWorldBuilderLamp>(*Selected) : TOptional<FWorldBuilderLamp>();
	}

	void MakeFold(FWorldBuilderTerrainData& Data, const FIntPoint& Foot, const float FaceDegrees)
	{
		// Two planes meet along the diagonal. Each rises along only one of the map axes.
		const float RisePerQuad = QuadCm * FMath::Tan(FMath::DegreesToRadians(FaceDegrees));
		const FIntPoint Count = Data.GetVertexCount();
		for (int32 Row = 0; Row < Count.Y; ++Row)
		{
			for (int32 Column = 0; Column < Count.X; ++Column)
			{
				Data.SetHeight(Column, Row, RisePerQuad * FMath::Max(Column - Foot.X, Row - Foot.Y));
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31TerrainMinimumBrushLeavesNoGapsTest,
	"RTS.WorldBuilder.Attack31.TerrainMinimumBrushLeavesNoGaps", WorldBuilderAttack31TerrainPrivate::Flags)

bool FWorldBuilderAttack31TerrainMinimumBrushLeavesNoGapsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31TerrainPrivate;
	constexpr int32 PatchQuads = 256;
	constexpr int32 StartColumn = 32;
	constexpr int32 EndColumn = 224;
	constexpr int32 Row = PatchQuads / 2;
	constexpr float MinimumRadiusM = 1.f;
	constexpr float HardEdge = 0.f;
	constexpr float FullStrength = 1.f;
	FBench Bench(PatchQuads);
	FWorldBuilderToolSettings& Settings = Bench.Editor.GetSettings();
	Settings.Tool = EWorldBuilderTool::Sculpt;
	Settings.SculptMode = EWorldBuilderSculptMode::Raise;
	Settings.RadiusM = MinimumRadiusM;
	Settings.Falloff = HardEdge;
	Settings.Strength = FullStrength;
	Bench.Editor.ApplySettings();
	Bench.DragInOneFrame(FIntPoint(StartColumn, Row), FIntPoint(EndColumn, Row));

	const FWorldBuilderTerrainData& Data = Bench.Terrain.GetData();
	TestTrue(TEXT("The height brush raises the ground at both ends of a quick drag"),
		Data.GetHeight(StartColumn, Row) > 0.f && Data.GetHeight(EndColumn, Row) > 0.f);
	int32 Unraised = 0;
	for (int32 Column = StartColumn + 1; Column < EndColumn; ++Column)
	{
		Unraised += Data.GetHeight(Column, Row) <= 0.f ? 1 : 0;
	}
	TestEqual(TEXT("A quick drag at the smallest brush size leaves no untouched gaps down the middle"), Unraised, 0);
	Bench.Editor.Undo();
	TestTrue(TEXT("One Undo restores the original flat ground along the drag"),
		not Data.GetHeights().ContainsByPredicate([](const float Height) { return Height > 0.f; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31TerrainFoldDoesNotCountAsSteeperThanItsFacesTest,
	"RTS.WorldBuilder.Attack31.TerrainFoldDoesNotCountAsSteeperThanItsFaces", WorldBuilderAttack31TerrainPrivate::Flags)

bool FWorldBuilderAttack31TerrainFoldDoesNotCountAsSteeperThanItsFacesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31TerrainPrivate;
	constexpr int32 PatchQuads = 16;
	constexpr float FaceDegrees = 30.f;
	constexpr float ThresholdDegrees = 35.f;
	constexpr float BelowFaceDegrees = 25.f;
	const FIntPoint Fold(PatchQuads / 2, PatchQuads / 2);
	FBench Bench(PatchQuads);
	MakeFold(Bench.Terrain.GetMutableData(), Fold, FaceDegrees);
	Bench.Editor.GetSettings().Tool = EWorldBuilderTool::Paint;
	Bench.Editor.GetSettings().PaintLayer = RockLayer;
	Bench.Editor.ApplySettings();

	const FWorldBuilderTerrainData& Data = Bench.Terrain.GetData();
	Bench.Editor.PaintSteepGround(RockLayer, BelowFaceDegrees);
	TestEqual(TEXT("A threshold below both faces paints the fold"),
		Data.GetWeight(RockLayer, Fold.X, Fold.Y), FWorldBuilderTerrainData::FullWeight);
	Bench.Editor.Undo();
	TestEqual(TEXT("Undo removes the paint from the fold"), Data.GetWeight(RockLayer, Fold.X, Fold.Y), NoPaint);
	Bench.Editor.PaintSteepGround(RockLayer, ThresholdDegrees);
	TestEqual(TEXT("Paint slopes set to 35 degrees leaves the meeting line of two 30 degree faces untouched"),
		Data.GetWeight(RockLayer, Fold.X, Fold.Y), NoPaint);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31TerrainAimRingWorksAtBothZoomsTest,
	"RTS.WorldBuilder.Attack31.TerrainAimRingWorksAtBothZooms", WorldBuilderAttack31TerrainPrivate::Flags)

bool FWorldBuilderAttack31TerrainAimRingWorksAtBothZoomsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31TerrainPrivate;
	constexpr double ZoomedInCm = 5000.0;
	constexpr double ZoomedOutCm = 18000.0;
	constexpr double CloseCm = 1.0;
	const FVector2D Foot = FVector2D::ZeroVector;
	const FVector2D Target(700.0, 1000.0);
	const TOptional<FWorldBuilderLamp> Near = DragAimRing(Foot, Target, ZoomedInCm);
	const TOptional<FWorldBuilderLamp> Far = DragAimRing(Foot, Target, ZoomedOutCm);
	if (not TestTrue(TEXT("The searchlight stays selected while using the aim ring at either zoom"), Near.IsSet() && Far.IsSet()))
	{
		return false;
	}

	TestTrue(TEXT("Zoomed in, dragging the aim ring changes where the beam ends and keeps the foot in place"),
		Near->Position.Equals(Foot, CloseCm) && WorldBuilderLamps::GetAim(*Near).Equals(Target, CloseCm));
	TestTrue(TEXT("Zoomed out, the same drag still aims the beam without moving the searchlight"),
		Far->Position.Equals(Foot, CloseCm) && WorldBuilderLamps::GetAim(*Far).Equals(Target, CloseCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31TerrainFogPercentUsesTemplateDensityTest,
	"RTS.WorldBuilder.Attack31.TerrainFogPercentUsesTemplateDensity", WorldBuilderAttack31TerrainPrivate::Flags)

bool FWorldBuilderAttack31TerrainFogPercentUsesTemplateDensityTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31TerrainPrivate;
	constexpr int32 PatchQuads = 8;
	constexpr float TemplateDensity = 0.006f;
	constexpr float DoubleDensity = 2.f;
	constexpr float DensityTolerance = 0.000001f;
	FBench Bench(PatchQuads);
	UExponentialHeightFogComponent& Fog = *NewObject<UExponentialHeightFogComponent>();
	Fog.SetFogDensity(TemplateDensity);
	FWorldBuilderDefaultLight& Defaults = Bench.Editor.*EditDefaultLight;
	Defaults.Fog = &Fog;
	Defaults.FogDensity = Fog.FogDensity;

	Bench.Editor.ChangeLighting([](FWorldBuilderLighting& Lighting) { Lighting.FogDensity = DoubleDensity; }, bIsFinal);
	TestEqual(TEXT("Fog at 200 percent doubles the landscape's own fog density"), Fog.FogDensity, TemplateDensity * DoubleDensity,
		DensityTolerance);
	Bench.Editor.Undo();
	TestEqual(TEXT("Undo restores the landscape's original fog density"), Fog.FogDensity, TemplateDensity, DensityTolerance);
	Bench.Editor.Redo();
	TestEqual(TEXT("Redo restores the chosen density without multiplying it a second time"), Fog.FogDensity, TemplateDensity * DoubleDensity,
		DensityTolerance);
	return true;
}

#endif
