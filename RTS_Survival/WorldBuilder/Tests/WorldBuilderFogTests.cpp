// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFogMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"

#include <limits>

namespace WorldBuilderFogTestsPrivate
{
	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Fog test"), TEXT("Test"), ComponentsPerSide);
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		return Document;
	}

	FWorldBuilderFog MakeSquare(FWorldBuilderDocument& Document, const FVector2D& Position, const float Yaw,
	                            const EWorldBuilderFogKind Kind)
	{
		FWorldBuilderFog Square;
		Square.Key = Document.TakeKey();
		Square.Position = Position;
		Square.SizeCm = FVector2D(4000.0, 2000.0);
		Square.Yaw = Yaw;
		Square.Look = WorldBuilderFogs::MakeLook(Kind);
		return Square;
	}

	/** @return Whether every number of a square is inside its limits. */
	bool GetIsInLimits(const FWorldBuilderFog& Square)
	{
		FWorldBuilderFog Limited = Square;
		WorldBuilderFogs::KeepInLimits(Limited);
		return Limited == Square;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFogShapeTest, "RTS.WorldBuilder.FogShape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFogShapeTest::RunTest(const FString&)
{
	constexpr double Reach = 200.0;
	constexpr double Close = 0.01;
	FWorldBuilderFog Square;
	Square.Key = 1;
	Square.Position = FVector2D(1000.0, 500.0);
	Square.SizeCm = FVector2D(6000.0, 4000.0);
	Square.Yaw = 90.f;
	// Turned by 90 degrees, the long side runs along Y.
	const FVector2D OnLongEnd(1000.0, 3500.0);
	const FVector2D OnCorner(-1000.0, 3500.0);
	TestTrue(TEXT("The middle is no handle"), WorldBuilderFogs::FindHandle(Square, Square.Position, Reach) == FIntPoint(0, 0));
	TestTrue(TEXT("A side"), WorldBuilderFogs::FindHandle(Square, OnLongEnd, Reach) == FIntPoint(1, 0));
	TestTrue(TEXT("A corner"), WorldBuilderFogs::FindHandle(Square, OnCorner, Reach) == FIntPoint(1, 1));
	TestTrue(TEXT("Far away on the line of a side"),
	         WorldBuilderFogs::FindHandle(Square, FVector2D(9000.0, 3500.0), Reach) == FIntPoint(0, 0));

	const FWorldBuilderFog Longer = WorldBuilderFogs::Resize(Square, FIntPoint(1, 0), FVector2D(300.0, 1000.0));
	TestTrue(TEXT("A side only changes its own direction"), Longer.SizeCm.Equals(FVector2D(7000.0, 4000.0), Close));
	TestTrue(TEXT("The middle moves half as far"), Longer.Position.Equals(FVector2D(1000.0, 1000.0), Close));
	const FWorldBuilderFog Corner = WorldBuilderFogs::Resize(Square, FIntPoint(1, 1), FVector2D(-1000.0, 1000.0));
	TestTrue(TEXT("A corner changes both"), Corner.SizeCm.Equals(FVector2D(7000.0, 5000.0), Close));
	TestTrue(TEXT("The corner across stays"),
	         WorldBuilderFogs::GetCorners(Corner)[2].Equals(WorldBuilderFogs::GetCorners(Square)[2], Close));
	const FWorldBuilderFog Smallest = WorldBuilderFogs::Resize(Square, FIntPoint(1, 0), FVector2D(0.0, -90000.0));
	TestTrue(TEXT("It stops at the smallest size"),
	         FMath::IsNearlyEqual(Smallest.SizeCm.X, static_cast<double>(WorldBuilderFogLimits::MinSizeCm), Close));
	TestTrue(TEXT("The side across stays there too"),
	         WorldBuilderFogs::GetCorners(Smallest)[2].Equals(WorldBuilderFogs::GetCorners(Square)[2], Close));

	FWorldBuilderFog Small = Square;
	Small.Key = 2;
	Small.SizeCm = FVector2D(1000.0, 1000.0);
	const TArray<FWorldBuilderFog> Both = {Square, Small};
	TestTrue(TEXT("The smaller square is picked"), WorldBuilderFogs::FindAt(Both, Square.Position) == &Both[1]);
	TestTrue(TEXT("Beside it the larger one"), WorldBuilderFogs::FindAt(Both, FVector2D(1000.0, 3000.0)) == &Both[0]);
	TestTrue(TEXT("Outside there is none"), WorldBuilderFogs::FindAt(Both, FVector2D(4000.0, 500.0)) == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFogFileTest, "RTS.WorldBuilder.FogFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFogFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderFogTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderFogKind::Count); ++Index)
	{
		const EWorldBuilderFogKind Kind = static_cast<EWorldBuilderFogKind>(Index);
		Document->Fog.Add(MakeSquare(*Document, FVector2D(Index * 500.0, -Index * 250.0), Index * 30.f, Kind));
		TestTrue(TEXT("A ready-made look is inside the limits"), GetIsInLimits(Document->Fog.Last()));
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("The file loads: ") + Error.ToString(), Loaded.IsValid() && Loaded->Fog.Num() == Document->Fog.Num()))
	{
		return false;
	}
	TSet<int32> Keys;
	for (int32 Index = 0; Index < Loaded->Fog.Num(); ++Index)
	{
		FWorldBuilderFog Square = Loaded->Fog[Index];
		Keys.Add(Square.Key);
		Square.Key = Document->Fog[Index].Key;
		TestTrue(TEXT("A square comes back as it was"), Square == Document->Fog[Index]);
	}
	TestEqual(TEXT("Every square has a key of its own"), Keys.Num(), Loaded->Fog.Num());

	FWorldBuilderFog& Odd = Document->Fog[0];
	Odd.Position = FVector2D(99000.0, -99000.0);
	Odd.SizeCm = FVector2D(1.0, 90000.0);
	Odd.Yaw = std::numeric_limits<float>::infinity();
	Odd.Look.Color = FLinearColor(-5.f, std::numeric_limits<float>::quiet_NaN(), 900.f);
	Odd.Look.CloudSizeCm = 0.f;
	Odd.Look.Density = 1000.f;
	Odd.Look.DriftCm = std::numeric_limits<float>::quiet_NaN();
	const TSharedPtr<FWorldBuilderDocument> Limited = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("Odd fog loads"), Limited.IsValid() && Limited->Fog.Num() == Document->Fog.Num()))
	{
		return false;
	}
	const double Half = Limited->Header.GetHalfExtentCm();
	TestTrue(TEXT("Every number is back in its limits"), GetIsInLimits(Limited->Fog[0]));
	TestTrue(TEXT("A square far away comes back to the edge"), Limited->Fog[0].Position.Equals(FVector2D(Half, -Half), 0.1));

	const FWorldBuilderFog Copy = Document->Fog[1];
	Document->Fog.Init(Copy, WorldBuilderFogLimits::MaxSquares + 1);
	TestFalse(TEXT("A file with too many squares is refused"),
	          FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFogMirrorTest, "RTS.WorldBuilder.FogMirror",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFogMirrorTest::RunTest(const FString&)
{
	using namespace WorldBuilderFogTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	const TArray<FWorldBuilderFog> Laid = {
		MakeSquare(*Document, FVector2D(-5000.0, 2000.0), 30.f, EWorldBuilderFogKind::BlackSmoke),
		// Lies in the north, where the copy goes.
		MakeSquare(*Document, FVector2D(6000.0, 1000.0), 0.f, EWorldBuilderFogKind::Dust),
		MakeSquare(*Document, FVector2D(0.0, -3000.0), 0.f, EWorldBuilderFogKind::MorningMist)
	};
	Document->Fog = Laid;
	const auto GetMiddle = [](FName) { return FVector2D::ZeroVector; };
	FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Skirmish);
	Options.Way = EWorldBuilderMirrorWay::Flip;
	Options.Side = EWorldBuilderMirrorSide::South;
	FWorldBuilderEdit Edit;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Edit);
	if (not TestEqual(TEXT("One copy, and the square on the seam is its own"), Document->Fog.Num(), 3))
	{
		return false;
	}
	const FWorldBuilderFog& Copy = Document->Fog.Last();
	TestTrue(TEXT("The copy lies across"), Copy.Position.Equals(FVector2D(5000.0, 2000.0), 0.1));
	TestTrue(TEXT("It is turned as in a mirror"), FMath::IsNearlyEqual(Copy.Yaw, 150.f, 0.1f));
	TestTrue(TEXT("The wind blows the same way"), Copy.Look == Laid[0].Look);
	TestTrue(TEXT("Undo has the fog from before"), Edit.FogBefore.IsSet() && Edit.FogBefore.GetValue() == Laid);
	FWorldBuilderEdit Again;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Again);
	TestFalse(TEXT("Mirroring twice changes nothing"), Again.FogAfter.IsSet());

	// The square is pulled over the seam while mirroring is on: its old twin has to go.
	const TArray<FWorldBuilderFog> Before = Document->Fog;
	Document->Fog[0].Position = FVector2D(7000.0, -8000.0);
	FWorldBuilderEdit Pull;
	Pull.FogBefore = Before;
	Pull.FogAfter = Document->Fog;
	FWorldBuilderEdit Follow;
	WorldBuilderAutoMirror::CopyContent(Options, GetMiddle, Pull, *Document, Follow);
	TestEqual(TEXT("Pulling a square over the seam leaves no old twin"), Document->Fog.Num(), Before.Num());
	TestTrue(TEXT("The square itself stays where it was pulled"), Document->Fog[0] == Pull.FogAfter.GetValue()[0]);

	Document->Fog = Laid;
	Options.bFog = false;
	FWorldBuilderEdit Off;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Off);
	TestTrue(TEXT("Without the option the fog stays"), Document->Fog == Laid && not Off.FogAfter.IsSet());

	const FWorldBuilderFog Source = Laid[0];
	Document->Fog.Reset();
	for (int32 Index = 0; Index < WorldBuilderFogLimits::MaxSquares; ++Index)
	{
		Document->Fog.Add(Source);
		Document->Fog.Last().Key = Document->TakeKey();
		Document->Fog.Last().Position.Y += Index * 100.0;
	}
	Options.bFog = true;
	TestFalse(TEXT("Too many squares are refused"), WorldBuilderMirror::FindProblem(*Document, Options, GetMiddle).IsEmpty());
	return true;
}

#endif
