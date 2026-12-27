// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderBrushSet.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFogEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLampEditor.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderFill.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack27TerrainPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float QuadCm = 100.f;
	constexpr int32 PatchQuads = WorldBuilderLimits::ComponentQuads;
	constexpr int32 PaintLayer = 1;
	constexpr uint8 Unpainted = 0;
	constexpr double HalfVertex = 0.5;

	FWorldBuilderTerrainData MakePatch()
	{
		FWorldBuilderTerrainData Terrain;
		Terrain.Initialise(FIntPoint(PatchQuads, PatchQuads), {TEXT("Grass"), TEXT("Rock")});
		return Terrain;
	}

	void RaiseSide(FWorldBuilderTerrainData& Terrain, const int32 FirstHighColumn, const float HeightCm)
	{
		for (int32 Row = 0; Row <= PatchQuads; ++Row)
		{
			for (int32 Column = FirstHighColumn; Column <= PatchQuads; ++Column)
			{
				Terrain.SetHeight(Column, Row, HeightCm);
			}
		}
	}

	FWorldBuilderLampMouse LookStraightDownAt(const FVector2D& Place)
	{
		constexpr double CameraHeightCm = 5000.0;
		return {FVector(Place, CameraHeightCm), FVector::DownVector, Place};
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TerrainBucketStopsAtOneQuadBankTest,
	"RTS.WorldBuilder.Attack27.TerrainBucketStopsAtOneQuadBank", WorldBuilderAttack27TerrainPrivate::Flags)

bool FWorldBuilderAttack27TerrainBucketStopsAtOneQuadBankTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TerrainPrivate;
	constexpr int32 FirstHighColumn = PatchQuads / 2;
	constexpr float BankDegrees = 40.f;
	constexpr float StopDegrees = 35.f;
	const float BankHeightCm = QuadCm * FMath::Tan(FMath::DegreesToRadians(BankDegrees));
	FWorldBuilderTerrainData Terrain = MakePatch();
	RaiseSide(Terrain, FirstHighColumn, BankHeightCm);

	const FWorldBuilderFillArea Area = WorldBuilderFill::FindArea(Terrain, FVector2D::ZeroVector, QuadCm, StopDegrees);
	WorldBuilderFill::Paint(Terrain, Area, PaintLayer);
	TestEqual(TEXT("The bucket paints the ground on the clicked side of the bank"),
		Terrain.GetWeight(PaintLayer, 0, PatchQuads), FWorldBuilderTerrainData::FullWeight);
	TestEqual(TEXT("A 40 degree bank stops a bucket set to 35 degrees before it paints the far plateau"),
		Terrain.GetWeight(PaintLayer, PatchQuads, PatchQuads), Unpainted);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TerrainSquareRampUsesBrushWidthTest,
	"RTS.WorldBuilder.Attack27.TerrainSquareRampUsesBrushWidth", WorldBuilderAttack27TerrainPrivate::Flags)

bool FWorldBuilderAttack27TerrainSquareRampUsesBrushWidthTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TerrainPrivate;
	const FIntPoint InsideSquareSweep(25, 20);
	const FIntPoint OutsideSquareSweep(25, 21);
	const FVector2D CenterAlongRamp(28.75, 16.25);
	constexpr float EndHeightCm = 1000.f;
	constexpr float RadiusInVertices = 4.f;
	constexpr float HardEdge = 0.f;
	FWorldBuilderTerrainData Terrain = MakePatch();
	FWorldBuilderBrushStamp Ramp;
	Ramp.StrokeStart = FVector2D(10.0, 10.0);
	Ramp.Center = FVector2D(40.0, 20.0);
	Ramp.Shape = EWorldBuilderBrushShape::Square;
	Ramp.Falloff = HardEdge;
	Ramp.Radius = RadiusInVertices;
	Terrain.SetHeight(static_cast<int32>(Ramp.Center.X), static_cast<int32>(Ramp.Center.Y), EndHeightCm);
	Ramp.RampEndHeightCm = Terrain.GetInterpolatedHeight(Ramp.Center);
	FWorldBuilderBrushStamp CrossSection = Ramp;
	CrossSection.Center = CenterAlongRamp;
	TestTrue(TEXT("A square placed along the ramp covers the inner sample"),
		WorldBuilderBrush::GetFalloffAlpha(CrossSection, FVector2D(InsideSquareSweep)) > 0.f);

	WorldBuilderBrush::LayRamp(Terrain, Ramp);
	TestTrue(TEXT("The ramp reaches the ground covered by the square brush along its path"),
		Terrain.GetHeight(InsideSquareSweep.X, InsideSquareSweep.Y) > Ramp.StrokeStartHeightCm);
	TestEqual(TEXT("Ground beyond the square brush stays flat"),
		Terrain.GetHeight(OutsideSquareSweep.X, OutsideSquareSweep.Y), Ramp.StrokeStartHeightCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TerrainCursorHitsBeforeLeavingTheMapTest,
	"RTS.WorldBuilder.Attack27.TerrainCursorHitsBeforeLeavingTheMap", WorldBuilderAttack27TerrainPrivate::Flags)

bool FWorldBuilderAttack27TerrainCursorHitsBeforeLeavingTheMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TerrainPrivate;
	constexpr double EyeHeightInQuads = 4.0;
	constexpr double DistanceInsideInQuads = 0.1;
	constexpr double NearCornerInQuads = 0.25;
	constexpr double ToleranceInQuads = 0.002;
	const FVector Direction = (FVector::ForwardVector + FVector::DownVector).GetSafeNormal();
	for (const int32 Components : {WorldBuilderLimits::SmallMapComponents, WorldBuilderLimits::LargeMapComponents})
	{
		UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>();
		const int32 Quads = Components * WorldBuilderLimits::ComponentQuads;
		Terrain->GetMutableData().Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		const double CellCm = Terrain->GetQuadSizeCm();
		const FBox Bounds = Terrain->GetWorldBounds();
		const FVector Expected(Bounds.Max.X - CellCm * DistanceInsideInQuads, Bounds.Max.Y - CellCm * NearCornerInQuads, Bounds.Max.Z);
		const FVector Eye = Expected - Direction * (CellCm * EyeHeightInQuads / -Direction.Z);
		FVector Hit = FVector::ZeroVector;
		const bool bHit = Terrain->Raycast(Eye, Direction, Hit);
		TestTrue(FString::Printf(TEXT("The cursor hits the visible ground just inside the corner on a %d-component map"), Components),
			bHit && Hit.Equals(Expected, CellCm * ToleranceInQuads));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TerrainRotatedFogCornerFollowsTheEdgeTest,
	"RTS.WorldBuilder.Attack27.TerrainRotatedFogCornerFollowsTheEdge", WorldBuilderAttack27TerrainPrivate::Flags)

bool FWorldBuilderAttack27TerrainRotatedFogCornerFollowsTheEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TerrainPrivate;
	constexpr double InsideEdgeCm = 100.0;
	constexpr double SideCm = 2000.0;
	constexpr float DiagonalYaw = 45.f;
	constexpr double CloseCm = 1.0;
	const FVector2D PullAlongEdge(0.0, 2000.0);
	constexpr bool bPlacesMore = false;
	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Fog edge"), TEXT("Highlands"), WorldBuilderLimits::SmallMapComponents);
	const double HalfMapCm = Document->Header.GetHalfExtentCm();
	const FVector2D Center(HalfMapCm - InsideEdgeCm, 0.0);
	const FVector2D HalfSide(SideCm * HalfVertex, SideCm * HalfVertex);
	const FVector2D HeldCorner = Center + HalfSide.GetRotated(DiagonalYaw);
	const FVector2D FixedCorner = Center - HalfSide.GetRotated(DiagonalYaw);
	FWorldBuilderFog Square;
	Square.SizeCm = FVector2D(SideCm, SideCm);
	Square.Yaw = DiagonalYaw;
	FWorldBuilderFogEditor Editor;
	Editor.Begin(*Document, [](FWorldBuilderEdit&&) {}, [] {});
	if (not TestTrue(TEXT("The angled fog sheet is pasted beside the map edge"), Editor.Paste(Square, Center)))
	{
		return false;
	}

	Editor.Press(HeldCorner, bPlacesMore);
	Editor.Hold(HeldCorner + PullAlongEdge);
	Editor.Release();
	const FWorldBuilderFog* const Resized = Editor.GetSelected();
	if (not TestNotNull(TEXT("The fog sheet stays selected after the drag"), Resized))
	{
		return false;
	}
	const FVector2D NewHalf = (Resized->SizeCm * HalfVertex).GetRotated(Resized->Yaw);
	TestTrue(TEXT("The corner under the cursor follows a drag parallel to the edge"),
		(Resized->Position + NewHalf).Equals(HeldCorner + PullAlongEdge, CloseCm));
	TestTrue(TEXT("The diagonally opposite corner stays fixed"), (Resized->Position - NewHalf).Equals(FixedCorner, CloseCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TerrainSteepSearchlightCanBeAimedTest,
	"RTS.WorldBuilder.Attack27.TerrainSteepSearchlightCanBeAimed", WorldBuilderAttack27TerrainPrivate::Flags)

bool FWorldBuilderAttack27TerrainSteepSearchlightCanBeAimedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27TerrainPrivate;
	constexpr float SteepTilt = 84.f;
	constexpr bool bPlacesMore = false;
	constexpr bool bIsFinal = true;
	constexpr double CloseCm = 1.0;
	constexpr float CloseDegrees = 0.1f;
	const FVector2D OriginalFoot = FVector2D::ZeroVector;
	const FVector2D NewAim(700.0, 1000.0);
	FWorldBuilderDocument Document;
	FWorldBuilderLampEditor Editor;
	Editor.Begin(Document, [](const FVector2D&) { return 0.0; }, [](FWorldBuilderEdit&&) {}, [] {});
	Editor.StartPlacing(EWorldBuilderLampKind::Searchlight);
	Editor.Press(LookStraightDownAt(OriginalFoot), bPlacesMore);
	Editor.Release();
	Editor.ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.Look.Tilt = SteepTilt; }, bIsFinal);
	const FWorldBuilderLamp* const Selected = Editor.GetSelected();
	if (not TestNotNull(TEXT("The steep searchlight is selected"), Selected))
	{
		return false;
	}

	const FVector2D AimRing = WorldBuilderLamps::GetAim(*Selected);
	Editor.Press(LookStraightDownAt(AimRing), bPlacesMore);
	Editor.Hold(NewAim);
	Editor.Release();
	TestTrue(TEXT("Dragging the aim ring leaves the foot of the searchlight in place"), Selected->Position.Equals(OriginalFoot, CloseCm));
	TestFalse(TEXT("Dragging the ring farther out lowers the angle of the beam"), FMath::IsNearlyEqual(Selected->Look.Tilt, SteepTilt, CloseDegrees));
	TestTrue(TEXT("The middle of the beam moves by the amount the player dragged the ring"),
		WorldBuilderLamps::GetAim(*Selected).Equals(NewAim, CloseCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27TerrainNamelessBrushSetIsSkippedTest,
	"RTS.WorldBuilder.Attack27.TerrainNamelessBrushSetIsSkipped", WorldBuilderAttack27TerrainPrivate::Flags)

bool FWorldBuilderAttack27TerrainNamelessBrushSetIsSkippedTest::RunTest(const FString&)
{
	const FString FileText = TEXT("Forest\tTree\tBush\n\tShrub\tRock\n");
	const TArray<FWorldBuilderBrushSet> Sets = WorldBuilderBrushSets::Read(FileText);
	TestEqual(TEXT("A row with an empty set name is skipped instead of using its first object as the name"), Sets.Num(), 1);
	if (not Sets.IsEmpty())
	{
		TestTrue(TEXT("The named brush still has its original name"), Sets[0].Name.Equals(TEXT("Forest"), ESearchCase::CaseSensitive));
		TestTrue(TEXT("The named brush still has both of its objects"), Sets[0].Members == TArray<FName>{TEXT("Tree"), TEXT("Bush")});
	}
	return true;
}

#endif
