// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack28TerrainPrivate
{
	// Install the in-memory parts of Begin and use the same commands as the controller and panels.
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadsMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, FogMember, UWorldBuilderEditor, M_FogSheets);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderLampLights>, LampsMember, UWorldBuilderEditor, M_LampLights);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), AddEditMember, UWorldBuilderEditor, AddEdit);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, RoadTerrainMember, AWorldBuilderRoadMeshes, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, ScaleMember, UWorldBuilderTerrain, M_LandscapeScale);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, OriginMember, UWorldBuilderTerrain, M_Origin);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float QuadCm = 100.f;
	constexpr int32 PatchQuads = 48;
	constexpr int32 RockLayer = 1;
	constexpr uint8 NoPaint = 0;
	constexpr double EyeAboveGroundCm = 5000.0;
	constexpr bool bPlacesMore = true;
	constexpr bool bIsFinal = true;
	const FVector2D FirstPlace = FVector2D::ZeroVector;
	const FVector2D NextPlace(900.0, 0.0);
	const TArray<FName> Layers = {TEXT("Grass"), TEXT("Rock")};

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Attack28 Terrain"), TEXT("Highlands"), WorldBuilderLimits::SmallMapComponents);
	}

	FWorldBuilderLampMouse LampMouse(const FVector2D& Ground)
	{
		return {FVector(Ground, EyeAboveGroundCm), FVector::DownVector, Ground};
	}

	/** A terrain patch with no landscape components, and a document and history used by the real editor. */
	struct FBench
	{
		TSharedRef<FWorldBuilderDocument> Document = MakeMap();
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>();
		UWorldBuilderTerrain& Terrain = *NewObject<UWorldBuilderTerrain>();

		FBench()
		{
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Terrain.GetMutableData().Initialise(FIntPoint(PatchQuads, PatchQuads), Layers);
			Terrain.*ScaleMember = FVector(QuadCm, QuadCm, 1.0);
			constexpr double HalfPatchCm = PatchQuads * QuadCm / 2.0;
			Terrain.*OriginMember = FVector(-HalfPatchCm, -HalfPatchCm, 0.0);
			AWorldBuilderRoadMeshes* const Roads = NewObject<AWorldBuilderRoadMeshes>();
			Roads->*RoadTerrainMember = &Terrain;
			AWorldBuilderLampLights* const Lamps = NewObject<AWorldBuilderLampLights>();
			Lamps->Init(Terrain);
			Editor.*DocumentMember = Document.ToSharedPtr();
			Editor.*TerrainMember = &Terrain;
			Editor.*StageMember = NewObject<AWorldBuilderObjectStage>();
			Editor.*RoadsMember = Roads;
			Editor.*FogMember = NewObject<AWorldBuilderFogSheets>();
			Editor.*LampsMember = Lamps;
			BeginLightTools();
		}

		void BeginLightTools()
		{
			const auto Add = [this](FWorldBuilderEdit&& Edit)
			{
				constexpr bool bMayMirror = true;
				(Editor.*AddEditMember)(MoveTemp(Edit), bMayMirror);
			};
			Editor.GetFog().Begin(*Document, Add, [] {});
			Editor.GetLamps().Begin(*Document, [this](const FVector2D& Place) { return Terrain.GetGroundZ(FVector(Place, 0.0)); }, Add, [] {});
		}

		FWorldBuilderPointer PointAt(const FVector2D& Place) const
		{
			FWorldBuilderPointer Pointer;
			Pointer.bIsOnGround = true;
			Pointer.Ground = FVector(Place, Terrain.GetGroundZ(FVector(Place, 0.0)));
			Pointer.RayStart = Pointer.Ground + FVector::UpVector * EyeAboveGroundCm;
			return Pointer;
		}

		void Click(const FVector2D& Place, const bool bShift)
		{
			FWorldBuilderPointer Pointer = PointAt(Place);
			Pointer.bShift = bShift;
			Editor.PressPrimary(Pointer);
			Editor.ReleasePrimary(Pointer);
		}

		void Drag(const FVector2D& From, const FVector2D& To)
		{
			constexpr float FrameSeconds = 1.f / 30.f;
			const FWorldBuilderPointer First = PointAt(From);
			Editor.PressPrimary(First);
			Editor.HoldPrimary(First, FrameSeconds);
			const FWorldBuilderPointer Last = PointAt(To);
			Editor.HoldPrimary(Last, FrameSeconds);
			Editor.ReleasePrimary(Last);
		}
	};

	void RaisePlateau(FWorldBuilderTerrainData& Terrain, const float HeightCm)
	{
		constexpr int32 FirstHighColumn = PatchQuads / 2;
		for (int32 Row = 0; Row <= PatchQuads; ++Row)
		{
			for (int32 Column = FirstHighColumn; Column <= PatchQuads; ++Column)
			{
				Terrain.SetHeight(Column, Row, HeightCm);
			}
		}
	}

	void DeleteAndReplaceLamp(FBench& Bench)
	{
		Bench.Editor.StartPlacingLamp(EWorldBuilderLampKind::StreetLamp);
		Bench.Click(FirstPlace, bPlacesMore);
		Bench.Editor.GetLamps().ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.bIsOffAtStart = true; }, bIsFinal);
		Bench.Editor.DeleteSelection();
		Bench.Click(NextPlace, not bPlacesMore);
	}

	void DeleteAndReplaceFog(FBench& Bench)
	{
		Bench.Editor.SetIsPlacingFog(true);
		Bench.Click(FirstPlace, bPlacesMore);
		Bench.Editor.GetFog().ChangeSelected([](FWorldBuilderFog& Square) { Square.bIsHiddenAtStart = true; }, bIsFinal);
		Bench.Editor.DeleteSelection();
		Bench.Click(NextPlace, not bPlacesMore);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TerrainCursorFindsNarrowCrestTest,
	"RTS.WorldBuilder.Attack28.TerrainCursorFindsNarrowCrest", WorldBuilderAttack28TerrainPrivate::Flags)

bool FWorldBuilderAttack28TerrainCursorFindsNarrowCrestTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TerrainPrivate;
	FBench Bench;
	const FIntPoint Crest(8, 8);
	constexpr float CrestHeightCm = 1000.f;
	constexpr double EyeColumn = 6.75;
	constexpr double EyeHeightCm = 850.0;
	constexpr double RayGrade = -0.01;
	constexpr double CloseCm = 0.5;
	const FVector Eye = Bench.Terrain.VertexToWorld(FVector2D(EyeColumn, Crest.Y)) + FVector::UpVector * EyeHeightCm;
	const FVector Direction = FVector(1.0, 0.0, RayGrade).GetSafeNormal();
	FVector Hit = FVector::ZeroVector;
	TestFalse(TEXT("Before raising the crest the shallow ray passes above the whole patch"), Bench.Terrain.Raycast(Eye, Direction, Hit));

	Bench.Terrain.GetMutableData().SetHeight(Crest.X, Crest.Y, CrestHeightCm);
	// Intersect the ray with the straight face rising from the previous vertex to the crest.
	const double FaceStartFromEyeCm = (Crest.X - 1 - EyeColumn) * QuadCm;
	const double FaceGrade = CrestHeightCm / QuadCm;
	const double ToHitCm = (EyeHeightCm + FaceStartFromEyeCm * FaceGrade) / (FaceGrade - RayGrade);
	const FVector Expected = Eye + FVector(ToHitCm, 0.0, ToHitCm * RayGrade);
	TestTrue(TEXT("The cursor hits the near face of the new crest before the far face"),
		Bench.Terrain.Raycast(Eye, Direction, Hit) && Hit.Equals(Expected, CloseCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TerrainFastStrokeHasNoHolesTest,
	"RTS.WorldBuilder.Attack28.TerrainFastStrokeHasNoHoles", WorldBuilderAttack28TerrainPrivate::Flags)

bool FWorldBuilderAttack28TerrainFastStrokeHasNoHolesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TerrainPrivate;
	FBench Bench;
	constexpr float RadiusM = 2.f;
	constexpr float HardEdge = 0.f;
	constexpr float FullStrength = 1.f;
	const FVector2D From(-600.0, 0.0);
	const FVector2D To(600.0, 0.0);
	const FWorldBuilderTerrainData& Data = Bench.Terrain.GetData();
	const FIntPoint Middle(PatchQuads / 2, PatchQuads / 2);
	FWorldBuilderToolSettings& Settings = Bench.Editor.GetSettings();
	Settings.Tool = EWorldBuilderTool::Sculpt;
	Settings.SculptMode = EWorldBuilderSculptMode::Raise;
	Settings.RadiusM = RadiusM;
	Settings.Falloff = HardEdge;
	Settings.Strength = FullStrength;
	Bench.Drag(From, To);
	TestTrue(TEXT("A quick drag that raises the ground reaches the middle of its path"), Data.GetHeight(Middle.X, Middle.Y) > 0.f);
	Bench.Editor.Undo();
	TestEqual(TEXT("Undo of the raise leaves the ground flat before painting"), Data.GetHeight(Middle.X, Middle.Y), 0.f);

	Settings.Tool = EWorldBuilderTool::Paint;
	Settings.PaintLayer = RockLayer;
	Bench.Editor.ApplySettings();
	Bench.Drag(From, To);
	TestTrue(TEXT("A quick drag with the paint brush leaves paint in the middle of its path"),
		Data.GetWeight(RockLayer, Middle.X, Middle.Y) > NoPaint);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TerrainPaintSlopesFindsNarrowBankTest,
	"RTS.WorldBuilder.Attack28.TerrainPaintSlopesFindsNarrowBank", WorldBuilderAttack28TerrainPrivate::Flags)

bool FWorldBuilderAttack28TerrainPaintSlopesFindsNarrowBankTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TerrainPrivate;
	FBench Bench;
	constexpr float BankDegrees = 42.f;
	constexpr float ThresholdDegrees = 35.f;
	constexpr int32 BankTop = PatchQuads / 2;
	constexpr int32 SampleRow = PatchQuads / 2;
	constexpr int32 PlateauInterior = PatchQuads * 3 / 4;
	FWorldBuilderTerrainData& Data = Bench.Terrain.GetMutableData();
	RaisePlateau(Data, QuadCm * FMath::Tan(FMath::DegreesToRadians(BankDegrees)));
	Bench.Editor.GetSettings().Tool = EWorldBuilderTool::Paint;
	Bench.Editor.GetSettings().PaintLayer = RockLayer;
	Bench.Editor.ApplySettings();
	Bench.Editor.FillWithLayer(RockLayer);
	Bench.Editor.Undo();
	Bench.Editor.PaintSteepGround(RockLayer, ThresholdDegrees);
	TestEqual(TEXT("The flat high ground keeps its old layer when only slopes are painted"),
		Data.GetWeight(RockLayer, PlateauInterior, SampleRow), NoPaint);
	TestTrue(TEXT("Paint slopes reaches the one-quad face that rises 42 degrees with a threshold of 35"),
		Data.GetWeight(RockLayer, BankTop - 1, SampleRow) > NoPaint || Data.GetWeight(RockLayer, BankTop, SampleRow) > NoPaint);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TerrainDeletedLookDoesNotHideReplacementTest,
	"RTS.WorldBuilder.Attack28.TerrainDeletedLookDoesNotHideReplacement", WorldBuilderAttack28TerrainPrivate::Flags)

bool FWorldBuilderAttack28TerrainDeletedLookDoesNotHideReplacementTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TerrainPrivate;
	FBench Bench;
	Bench.Editor.GetSettings().Tool = EWorldBuilderTool::Light;
	Bench.Editor.ApplySettings();
	DeleteAndReplaceLamp(Bench);
	const TArray<FWorldBuilderLamp>& Lamps = Bench.Document->Lamps;
	if (TestEqual(TEXT("Only the replacement light remains after Delete and the next click"), Lamps.Num(), 1))
	{
		TestTrue(TEXT("The remaining light is at the new placement point"), Lamps[0].Position.Equals(NextPlace));
		TestFalse(TEXT("The replacement light is on when the match starts"), Lamps[0].bIsOffAtStart);
	}
	DeleteAndReplaceFog(Bench);
	const TArray<FWorldBuilderFog>& Squares = Bench.Document->Fog;
	if (TestEqual(TEXT("Only the replacement fog sheet remains after Delete and the next click"), Squares.Num(), 1))
	{
		TestTrue(TEXT("The remaining fog sheet is at the new placement point"), Squares[0].Position.Equals(NextPlace));
		TestFalse(TEXT("The replacement fog sheet is visible when the match starts"), Squares[0].bIsHiddenAtStart);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TerrainAimFollowsTheRaisedGroundTest,
	"RTS.WorldBuilder.Attack28.TerrainAimFollowsTheRaisedGround", WorldBuilderAttack28TerrainPrivate::Flags)

bool FWorldBuilderAttack28TerrainAimFollowsTheRaisedGroundTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TerrainPrivate;
	FBench Bench;
	FWorldBuilderLampEditor& Lamps = Bench.Editor.GetLamps();
	// The original ring is along the ledge on low ground. The target is up on the ledge.
	const FVector2D Foot(-100.0, 0.0);
	const FVector2D Target(1500.0, 0.0);
	constexpr float TurnAlongLedge = 90.f;
	constexpr float PlateauCm = 450.f;
	constexpr double AimToleranceCm = 1.0;
	Lamps.StartPlacing(EWorldBuilderLampKind::Searchlight);
	(void)Lamps.Press(LampMouse(Foot), not bPlacesMore);
	Lamps.Release();
	Lamps.RotateSelected(TurnAlongLedge);
	const FWorldBuilderLamp* const Lamp = Lamps.GetSelected();
	if (not TestNotNull(TEXT("The newly placed searchlight is selected"), Lamp))
	{
		return false;
	}
	RaisePlateau(Bench.Terrain.GetMutableData(), PlateauCm);
	const FVector2D OldRing = WorldBuilderLamps::GetAim(*Lamp);
	(void)Lamps.Press(LampMouse(OldRing), not bPlacesMore);
	Lamps.Hold(Target);
	Lamps.Release();
	const FWorldBuilderLamp& Aimed = Lamps.GetShown();
	TestTrue(TEXT("Dragging the ring onto the raised ground leaves the foot in place"), Aimed.Position.Equals(Foot, AimToleranceCm));
	const double BeamDrop = FVector2D::Distance(Foot, Target) * FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Aimed.Look.Tilt)));
	const double BulbCm = Bench.Terrain.GetGroundZ(FVector(Foot, 0.0)) + Aimed.Look.HeightCm;
	TestTrue(TEXT("The centre of the beam reaches the elevation of the uphill target"),
		FMath::IsNearlyEqual(BulbCm - BeamDrop, PlateauCm, AimToleranceCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TerrainPlacingLightKeepsFogHiddenTest,
	"RTS.WorldBuilder.Attack28.TerrainPlacingLightKeepsFogHidden", WorldBuilderAttack28TerrainPrivate::Flags)

bool FWorldBuilderAttack28TerrainPlacingLightKeepsFogHiddenTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TerrainPrivate;
	FBench Bench;
	Bench.Editor.GetSettings().Tool = EWorldBuilderTool::Light;
	Bench.Editor.ApplySettings();
	Bench.Editor.SetIsPlacingFog(true);
	Bench.Click(FirstPlace, not bPlacesMore);
	Bench.Editor.ChangeView([](FWorldBuilderViewOptions& View) { View.SetIsShown(EWorldBuilderLayer::Fog, false); });
	Bench.Editor.StartPlacingLamp(EWorldBuilderLampKind::StreetLamp);
	TestFalse(TEXT("Picking a lamp preset leaves the fog hidden in the same tool"), Bench.Editor.GetIsShown(EWorldBuilderLayer::Fog));
	Bench.Click(NextPlace, bPlacesMore);
	TestEqual(TEXT("The placement click adds the lamp"), Bench.Document->Lamps.Num(), 1);
	TestFalse(TEXT("The placement click leaves the unrelated fog layer hidden"), Bench.Editor.GetIsShown(EWorldBuilderLayer::Fog));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TerrainLoadedCloudMaskCanBeSwitchedOffTest,
	"RTS.WorldBuilder.Attack28.TerrainLoadedCloudMaskCanBeSwitchedOff", WorldBuilderAttack28TerrainPrivate::Flags)

bool FWorldBuilderAttack28TerrainLoadedCloudMaskCanBeSwitchedOffTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TerrainPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	const int32 Quads = Map->Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
	Map->Terrain.Initialise(FIntPoint(Quads, Quads), Layers);
	FWorldBuilderLightFunction& Clouds = Map->LightFunction;
	Clouds = WorldBuilderLightFunctions::Make(EWorldBuilderLightFunction::Masks);
	WorldBuilderLightFunctions::ToggleMask(Clouds, EWorldBuilderCloudMask::Puffy);
	// A foreign file repeats Broad. The editor offers one switch for each mask.
	Clouds.Layers.Add(FWorldBuilderCloudLayer());
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
	if (not TestTrue(TEXT("The map with a repeated cloud mask opens"), Opened.IsValid()))
	{
		return false;
	}
	FWorldBuilderLightFunction& Shown = Opened->LightFunction;
	WorldBuilderLightFunctions::ToggleMask(Shown, EWorldBuilderCloudMask::Broad);
	TestNull(TEXT("One click on the Broad mask turns it off completely"), Shown.FindLayer(EWorldBuilderCloudMask::Broad));
	TestNotNull(TEXT("The Puffy mask remains on when Broad is switched off"), Shown.FindLayer(EWorldBuilderCloudMask::Puffy));
	return true;
}

#endif
