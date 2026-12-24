// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCameraViews.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPathing.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPathingWorker.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderViewOptions.h"

namespace WorldBuilderViewTestsPrivate
{
	constexpr int32 Quads = 64;
	constexpr int32 WallAt = 32;
	constexpr float WallCm = 600.f;

	/** @param Gap Vertices of the wall that stay low, so vehicles can pass. */
	FWorldBuilderPathingInput MakeWalled(const int32 Gap)
	{
		FWorldBuilderPathingInput Input;
		Input.Terrain.Initialise(FIntPoint(Quads, Quads), {});
		Input.FirstStart = FVector2D(8.0, 32.0);
		for (int32 Y = Gap; Y <= Quads; ++Y)
		{
			Input.Terrain.SetHeight(WallAt, Y, WallCm);
		}
		return Input;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPathingTest, "RTS.WorldBuilder.Pathing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderPathingTest::RunTest(const FString&)
{
	using namespace WorldBuilderViewTestsPrivate;
	const FWorldBuilderPathingMap Closed = WorldBuilderPathing::MakeMap(MakeWalled(0));
	// The slope is that of the ground on both sides of a vertex, so the narrow top of the wall itself counts as flat.
	TestTrue(TEXT("The wall is too steep"), Closed.Get(WallAt - 1, 32) == EWorldBuilderPathing::Blocked
	         && Closed.Get(WallAt + 1, 32) == EWorldBuilderPathing::Blocked);
	TestTrue(TEXT("Nobody gets on top of it"), Closed.Get(WallAt, 32) == EWorldBuilderPathing::CutOff);
	TestTrue(TEXT("The side of the start is free"), Closed.Get(20, 32) == EWorldBuilderPathing::Free);
	TestTrue(TEXT("Behind the wall is cut off"), Closed.Get(50, 32) == EWorldBuilderPathing::CutOff);

	constexpr int32 WideGap = 20;
	const FWorldBuilderPathingMap Open = WorldBuilderPathing::MakeMap(MakeWalled(WideGap));
	TestTrue(TEXT("Through a gap vehicles get there"), Open.Get(50, 32) == EWorldBuilderPathing::Free);
	TestEqual(TEXT("Only the top of the wall is cut off then"), Open.CutOffCount, Quads - WideGap);

	FWorldBuilderPathingInput NoStart = MakeWalled(0);
	NoStart.FirstStart.Reset();
	TestEqual(TEXT("Without a start nothing is cut off"), WorldBuilderPathing::MakeMap(NoStart).CutOffCount, 0);

	FWorldBuilderPathingInput Plugged = MakeWalled(WideGap);
	Plugged.Blocks.Add({FVector2D(WallAt, 0.0), static_cast<double>(WideGap) + 2.0});
	const FWorldBuilderPathingMap Shut = WorldBuilderPathing::MakeMap(Plugged);
	TestTrue(TEXT("An object blocks the ground"), Shut.Get(WallAt, 5) == EWorldBuilderPathing::Blocked);
	TestTrue(TEXT("An object in the gap shuts it"), Shut.Get(50, 40) == EWorldBuilderPathing::CutOff);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPathingWorkerTest, "RTS.WorldBuilder.PathingWorker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderPathingWorkerTest::RunTest(const FString&)
{
	using namespace WorldBuilderViewTestsPrivate;
	FWorldBuilderPathingWorker Worker;
	int32 Copies = 0;
	const auto MakeInput = [&Copies] { ++Copies; return MakeWalled(0); };
	Worker.MarkOld();
	TestFalse(TEXT("It waits for more changes"), Worker.Tick(true, MakeInput));
	Worker.MarkOld(true);
	TestFalse(TEXT("It waits for the end of a stroke"), Worker.Tick(false, MakeInput));
	TestEqual(TEXT("And copies nothing until then"), Copies, 0);
	bool bHasNew = Worker.Tick(true, MakeInput);
	const double Latest = FPlatformTime::Seconds() + 10.0;
	while (not bHasNew && FPlatformTime::Seconds() < Latest)
	{
		FPlatformProcess::Sleep(0.005f);
		bHasNew = Worker.Tick(true, MakeInput);
	}
	TestTrue(TEXT("The answer arrives"), bHasNew && Worker.GetMap().CutOffCount > 0);
	TestFalse(TEXT("Then it rests"), Worker.GetIsBusy() || Worker.Tick(true, MakeInput));
	TestEqual(TEXT("After one copy"), Copies, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderGridTest, "RTS.WorldBuilder.Grid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderGridTest::RunTest(const FString&)
{
	constexpr double SizeCm = 500.0;
	constexpr double LimitCm = 10200.0;
	const FVector2D Place(1240.0, -1260.0);
	const FVector2D Snapped = WorldBuilderGrid::Snap(Place, SizeCm, LimitCm);
	TestEqual(TEXT("The nearest crossing"), Snapped, FVector2D(1000.0, -1500.0));
	TestEqual(TEXT("A mirrored place snaps to the mirrored crossing"), WorldBuilderGrid::Snap(-Place, SizeCm, LimitCm), -Snapped);
	TestEqual(TEXT("Never outside the map"), WorldBuilderGrid::Snap(FVector2D(99999.0, -99999.0), SizeCm, LimitCm),
	          FVector2D(10000.0, -10000.0));
	TestEqual(TEXT("Without a grid the place stays"), WorldBuilderGrid::Snap(Place, 0.0, LimitCm), Place);
	TestEqual(TEXT("A copy moves by whole cells"), WorldBuilderGrid::GetWholeCells(400.0, SizeCm), SizeCm);
	TestEqual(TEXT("At least as far as without a grid"), WorldBuilderGrid::GetWholeCells(400.0, 100.0), 400.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLayersTest, "RTS.WorldBuilder.Layers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderLayersTest::RunTest(const FString&)
{
	FWorldBuilderViewOptions View;
	TestTrue(TEXT("A map starts with everything"), View.GetShowsAll());
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderLayer::Count); ++Index)
	{
		const EWorldBuilderLayer Layer = static_cast<EWorldBuilderLayer>(Index);
		View.ShowAll();
		View.SetIsShown(Layer, false);
		TestFalse(TEXT("The layer is hidden"), View.GetIsShown(Layer));
		const EWorldBuilderLayer Next = static_cast<EWorldBuilderLayer>((Index + 1) % static_cast<int32>(EWorldBuilderLayer::Count));
		TestTrue(TEXT("Another one is not"), View.GetIsShown(Next));
		View.SetIsShown(Layer, true);
		TestTrue(TEXT("It comes back"), View.GetShowsAll());
	}
	TestTrue(TEXT("Units have their own layer"), WorldBuilderLayers::Get(EWorldBuilderPalette::Units) == EWorldBuilderLayer::Units);
	TestTrue(TEXT("A tool knows its layer"),
	         WorldBuilderLayers::GetOfTool(EWorldBuilderTool::Roads).Contains(EWorldBuilderLayer::Roads));
	TestTrue(TEXT("Sculpting needs no layer"), WorldBuilderLayers::GetOfTool(EWorldBuilderTool::Sculpt).IsEmpty());

	FWorldBuilderKeptView Kept{FGuid::NewGuid(), FWorldBuilderViewOptions()};
	Kept.Options.bShowsGrid = true;
	Kept.Options.SetIsShown(EWorldBuilderLayer::Fog, false);
	TestFalse(TEXT("After a test match the layer is still hidden"), Kept.GetFor(Kept.MapId).GetShowsAll());
	const FWorldBuilderViewOptions Other = Kept.GetFor(FGuid::NewGuid());
	TestTrue(TEXT("Another map shows everything, with the same grid"), Other.GetShowsAll() && Other.bShowsGrid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCameraViewsTest, "RTS.WorldBuilder.CameraViews",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderCameraViewsTest::RunTest(const FString&)
{
	FWorldBuilderView View;
	View.Focus = FVector2D(-12345.0, 678.0);
	View.Yaw = 90.f;
	View.Pitch = -60.f;
	View.DistanceCm = 9000.f;
	const TOptional<FWorldBuilderView> Read = WorldBuilderCameraViews::FromText(WorldBuilderCameraViews::ToText(View));
	TestTrue(TEXT("A view survives the settings"), Read.IsSet() && Read.GetValue() == View);
	TestFalse(TEXT("A damaged line is no view"), WorldBuilderCameraViews::FromText(TEXT("1 2 three 4 5")).IsSet());
	TestFalse(TEXT("A short line is no view"), WorldBuilderCameraViews::FromText(TEXT("1 2")).IsSet());

	FWorldBuilderCameraFlight Flight;
	Flight.Start(FWorldBuilderView(), View);
	const FWorldBuilderView Midway = Flight.Advance(0.1f);
	TestTrue(TEXT("The camera moves smoothly"), Flight.GetIsFlying() && Midway.Focus.X < 0.0 && Midway.Focus.X > View.Focus.X);
	constexpr float LongSeconds = 5.f;
	TestTrue(TEXT("It arrives exactly"), Flight.Advance(LongSeconds) == View && not Flight.GetIsFlying());
	return true;
}

#endif
