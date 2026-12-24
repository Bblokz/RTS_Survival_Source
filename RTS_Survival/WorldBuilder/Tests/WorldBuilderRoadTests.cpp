// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"

namespace WorldBuilderRoadTestsPrivate
{
	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		// A map file only loads with a size that the dialog for a new map offers.
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Road test"), TEXT("Test"), ComponentsPerSide);
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		return Document;
	}

	FWorldBuilderRoad MakeRoad(FWorldBuilderDocument& Document, const EWorldBuilderRoadKind Kind, const TArray<FVector2D>& Points)
	{
		FWorldBuilderRoad Road;
		Road.Key = Document.TakeKey();
		Road.Kind = Kind;
		Road.WidthCm = WorldBuilderRoads::GetDefaultWidthCm(Kind);
		Road.Points = Points;
		return Road;
	}

	/** @return Whether both lists hold the same roads; the keys may differ. */
	bool GetLooksSame(TArray<FWorldBuilderRoad> One, const TArray<FWorldBuilderRoad>& Other)
	{
		for (int32 Index = 0; Index < One.Num() && Index < Other.Num(); ++Index)
		{
			One[Index].Key = Other[Index].Key;
		}
		return One == Other;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCliffTest, "RTS.WorldBuilder.Cliff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderCliffTest::RunTest(const FString&)
{
	FWorldBuilderTerrainData Terrain;
	Terrain.Initialise(FIntPoint(64, 64), {TEXT("Grass")});
	FWorldBuilderBrushStamp Stamp;
	Stamp.Radius = 8.f;
	Stamp.CliffHeightCm = 500.f;
	Stamp.Center = FVector2D(44.0, 32.0);
	Stamp.PreviousCenter = FVector2D(20.0, 32.0);
	WorldBuilderBrush::Sculpt(Terrain, EWorldBuilderSculptMode::CliffUp, Stamp);
	TestEqual(TEXT("The top is one step up"), Terrain.GetHeight(44, 32), 500.f);
	TestEqual(TEXT("The way between two stamps is covered"), Terrain.GetHeight(32, 32), 500.f);
	TestEqual(TEXT("The ground outside stays"), Terrain.GetHeight(32, 41), 0.f);
	const TArray<float> Once = Terrain.GetHeights();
	WorldBuilderBrush::Sculpt(Terrain, EWorldBuilderSculptMode::CliffUp, Stamp);
	TestTrue(TEXT("The same stroke again changes nothing"), Terrain.GetHeights() == Once);
	Stamp.PreviousCenter.Reset();
	Stamp.Center = FVector2D(32.0, 32.0);
	Stamp.StrokeStartHeightCm = 500.f;
	Stamp.Radius = 4.f;
	WorldBuilderBrush::Sculpt(Terrain, EWorldBuilderSculptMode::CliffDown, Stamp);
	TestEqual(TEXT("Down goes back to the ground"), Terrain.GetHeight(32, 32), 0.f);
	TestEqual(TEXT("The rest of the top stays"), Terrain.GetHeight(44, 32), 500.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRoadCurveTest, "RTS.WorldBuilder.RoadCurve",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderRoadCurveTest::RunTest(const FString&)
{
	const TArray<FVector2D> Points = {FVector2D::ZeroVector, FVector2D(4000.0, 0.0), FVector2D(4000.0, 6000.0), FVector2D(9000.0, 6000.0)};
	const FWorldBuilderRoadCurve Curve(Points);
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		FVector2D Nearest = FVector2D::ZeroVector;
		int32 PointBefore = INDEX_NONE;
		TestTrue(TEXT("The road runs through its points"), Curve.FindNearest(Points[Index], Nearest, PointBefore) < 0.1);
	}
	TestTrue(TEXT("It starts at the first point"), Curve.GetPosition(0.0).Equals(Points[0], 0.1));
	TestTrue(TEXT("It ends at the last point"), Curve.GetPosition(Curve.GetLength()).Equals(Points.Last(), 0.1));
	TestTrue(TEXT("The bends are not much longer than the straight way"), Curve.GetLength() > 14000.0 && Curve.GetLength() < 18000.0);
	TestTrue(TEXT("Every point has its distance"), Curve.GetPosition(Curve.GetDistanceOfPoint(2)).Equals(Points[2], 0.1)
	         && Curve.GetDistanceOfPoint(3) == Curve.GetLength() && Curve.GetDistanceOfPoint(0) == 0.0);
	const FWorldBuilderRoadCurve Straight({FVector2D::ZeroVector, FVector2D(1000.0, 0.0)});
	TestTrue(TEXT("Two points make a straight road"), Straight.GetPosition(500.0).Equals(FVector2D(500.0, 0.0), 0.1));
	const FWorldBuilderRoadCurve Same({FVector2D(5.0, 5.0), FVector2D(5.0, 5.0), FVector2D(5.0, 5.0)});
	TestTrue(TEXT("Points on one place do no harm"), Same.GetLength() < 0.1 && Same.GetPosition(1.0).Equals(FVector2D(5.0, 5.0), 0.1));
	const FWorldBuilderRoadCurve Empty({FVector2D(5.0, 5.0)});
	TestEqual(TEXT("One point is no road"), Empty.GetLength(), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRoadFileTest, "RTS.WorldBuilder.RoadFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderRoadFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderRoadTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	Document->Roads = {
		MakeRoad(*Document, EWorldBuilderRoadKind::Cobbles, {FVector2D(-1000.0, 0.0), FVector2D(500.0, 700.0), FVector2D(2000.0, 0.0)}),
		MakeRoad(*Document, EWorldBuilderRoadKind::Footpath, {FVector2D(0.0, 0.0), FVector2D(0.0, 3000.0)})
	};
	const TArray<uint8> Good = Document->ToBytes();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Good, Error);
	if (not TestTrue(TEXT("The file loads: ") + Error.ToString(), Loaded.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The roads come back"), GetLooksSame(Loaded->Roads, Document->Roads));
	TestTrue(TEXT("Every road has a key of its own"), Loaded->Roads.Num() == 2 && Loaded->Roads[0].Key != Loaded->Roads[1].Key);

	Document->Roads[0].Points[1] = FVector2D(99000.0, -99000.0);
	Document->Roads[1].Points.SetNum(1);
	Document->Roads[0].WidthCm = 90000.f;
	const TSharedPtr<FWorldBuilderDocument> Odd = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("Odd roads load"), Odd.IsValid() && Odd->Roads.Num() == 1))
	{
		return false;
	}
	const double Half = Odd->Header.GetHalfExtentCm();
	TestTrue(TEXT("A point far away comes back to the edge"), Odd->Roads[0].Points[1].Equals(FVector2D(Half, -Half), 0.1));
	TestEqual(TEXT("The width stays in its limits"), Odd->Roads[0].WidthCm, WorldBuilderRoadLimits::MaxWidthCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRoadMirrorTest, "RTS.WorldBuilder.RoadMirror",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderRoadMirrorTest::RunTest(const FString&)
{
	using namespace WorldBuilderRoadTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	const TArray<FWorldBuilderRoad> Laid = {
		// Crosses the seam twice, so two parts of it lie in the south.
		MakeRoad(*Document, EWorldBuilderRoadKind::Asphalt, {
			FVector2D(-4000.0, -3000.0), FVector2D(2000.0, -3000.0), FVector2D(2000.0, 3000.0), FVector2D(-4000.0, 3000.0)
		}),
		MakeRoad(*Document, EWorldBuilderRoadKind::Gravel, {FVector2D(5000.0, 0.0), FVector2D(6000.0, 1000.0)})
	};
	Document->Roads = Laid;
	const auto GetMiddle = [](FName) { return FVector2D::ZeroVector; };
	FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Skirmish);
	Options.Way = EWorldBuilderMirrorWay::Flip;
	Options.Side = EWorldBuilderMirrorSide::South;
	FWorldBuilderEdit Edit;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Edit);
	if (not TestEqual(TEXT("Two parts and their copies"), Document->Roads.Num(), 4))
	{
		return false;
	}
	TestTrue(TEXT("Both parts end on the seam"), FMath::Abs(Document->Roads[0].Points.Last().X) < 0.1
	         && FMath::Abs(Document->Roads[1].Points[0].X) < 0.1);
	TestTrue(TEXT("A copy goes on from there"), Document->Roads[2].Points.Last().Equals(Document->Roads[0].Points.Last(), 0.2));
	TestTrue(TEXT("Undo has the roads from before"), Edit.RoadsBefore.IsSet() && Edit.RoadsBefore.GetValue() == Laid);
	FWorldBuilderEdit Again;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Again);
	TestFalse(TEXT("Mirroring twice changes nothing"), Again.RoadsAfter.IsSet());

	Document->Roads = {MakeRoad(*Document, EWorldBuilderRoadKind::Asphalt, {FVector2D(-4000.0, 500.0), FVector2D(4000.0, 700.0)})};
	Options.Way = EWorldBuilderMirrorWay::Turn;
	FWorldBuilderEdit Turned;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Turned);
	TestTrue(TEXT("Turned, a road beside the middle meets its copy there"), Document->Roads.Num() == 2
	         && Document->Roads[0].Points.Last().IsNearlyZero(0.1) && Document->Roads[1].Points.Last().IsNearlyZero(0.1));
	Options.Way = EWorldBuilderMirrorWay::Flip;

	Document->Roads = Laid;
	Options.bClearRest = false;
	FWorldBuilderEdit Kept;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Kept);
	TestEqual(TEXT("A road on the other side stays, one that crosses is cut"), Document->Roads.Num(), 5);
	TestTrue(TEXT("That road is unchanged"), Document->Roads.Contains(Laid[1]));
	FWorldBuilderEdit KeptAgain;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, KeptAgain);
	TestFalse(TEXT("Twice changes nothing there either"), KeptAgain.RoadsAfter.IsSet());
	return true;
}

#endif
