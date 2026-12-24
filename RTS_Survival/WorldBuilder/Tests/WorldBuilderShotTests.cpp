// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderIntro.h"

namespace WorldBuilderShotTestsPrivate
{
	TArray<FWorldBuilderShot> MakeShots()
	{
		FWorldBuilderShot First;
		First.From = {FVector2D(1000.0, 2000.0), 170.f, -50.f, 6000.f};
		First.To = {FVector2D(3000.0, 2000.0), -170.f, -60.f, 8000.f};
		First.Seconds = 4.f;
		First.Caption = TEXT("The Bridge");
		FWorldBuilderShot Second;
		Second.From = {FVector2D(-5000.0, 0.0), 0.f, -70.f, 9000.f};
		Second.To = Second.From;
		Second.Seconds = 6.f;
		return {First, Second};
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderShotFileTest, "RTS.WorldBuilder.IntroFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderShotFileTest::RunTest(const FString&)
{
	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Intro"), TEXT("Highlands"), WorldBuilderLimits::SmallMapComponents);
	Document->Header.Type = EWorldBuilderMapType::Mission;
	Document->Mission.Shots = WorldBuilderShotTestsPrivate::MakeShots();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("The map loads"), Loaded.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The shots are the same"), Loaded->Mission.Shots == Document->Mission.Shots);

	FWorldBuilderShot& Wild = Document->Mission.Shots[0];
	Wild.From.Pitch = 10.f;
	Wild.From.DistanceCm = MAX_flt;
	Wild.Seconds = -1.f;
	Wild.Caption = FString::ChrN(WorldBuilderShotLimits::MaxCaptionLength * 2, TEXT('a'));
	const TSharedPtr<FWorldBuilderDocument> Tamed = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("A map with wild numbers loads"), Tamed.IsValid()))
	{
		return false;
	}
	const FWorldBuilderShot& Shot = Tamed->Mission.Shots[0];
	TestTrue(TEXT("The view fits the match camera"), Shot.From == Shot.From.GetClamped());
	TestEqual(TEXT("The length has a minimum"), Shot.Seconds, WorldBuilderShotLimits::MinSeconds);
	TestEqual(TEXT("The caption is cut"), Shot.Caption.Len(), WorldBuilderShotLimits::MaxCaptionLength);

	Document->Mission.Shots.SetNum(WorldBuilderShotLimits::MaxShots + 1);
	TestFalse(TEXT("Too many shots are refused"), FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderShotMoveTest, "RTS.WorldBuilder.IntroMove",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderShotMoveTest::RunTest(const FString&)
{
	const TArray<FWorldBuilderShot> Shots = WorldBuilderShotTestsPrivate::MakeShots();
	const FWorldBuilderView Before = {FVector2D(-9000.0, -9000.0), 45.f, -80.f, 3000.f};
	constexpr float Middle = 2.f;
	constexpr float InSecond = 4.f;
	constexpr float Late = 9.f;
	constexpr float Tolerance = 0.01f;
	TestEqual(TEXT("Total length"), WorldBuilderShots::GetTotalSeconds(Shots), 10.f);
	TestEqual(TEXT("First shot"), WorldBuilderShots::FindShotAt(Shots, 0.f), 0);
	TestEqual(TEXT("Second shot"), WorldBuilderShots::FindShotAt(Shots, InSecond), 1);
	TestEqual(TEXT("Over"), WorldBuilderShots::FindShotAt(Shots, 10.f), static_cast<int32>(INDEX_NONE));

	TestTrue(TEXT("Begins where the camera was"), WorldBuilderShots::GetViewAt(Shots, Before, 0.f).Focus.Equals(Before.Focus));
	const FWorldBuilderView Half = WorldBuilderShots::GetViewAt(Shots, Before, Middle);
	TestTrue(TEXT("Half way"), Half.Focus.Equals(FVector2D(2000.0, 2000.0), 1.0));
	TestEqual(TEXT("Turns the short way"), FMath::Abs(FRotator3f::NormalizeAxis(Half.Yaw)), 180.f, Tolerance);
	TestTrue(TEXT("The next shot begins where the last one ended"),
	         WorldBuilderShots::GetViewAt(Shots, Before, InSecond).Focus.Equals(Shots[0].To.Focus, 1.0));
	TestTrue(TEXT("And comes to its own view"), WorldBuilderShots::GetViewAt(Shots, Before, Late).Focus.Equals(Shots[1].To.Focus, 1.0));
	TestTrue(TEXT("Stays there"), WorldBuilderShots::GetViewAt(Shots, Before, 20.f) == Shots[1].To);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderShotTourTest, "RTS.WorldBuilder.IntroTour",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderShotTourTest::RunTest(const FString&)
{
	const TArray<FWorldBuilderShot> Shots = WorldBuilderShotTestsPrivate::MakeShots();
	const TArray<FMissionCameraTourShot> Tour = WorldBuilderIntro::MakeTour(Shots, [](const FVector2D& Place) { return Place.X * 0.1; });
	if (not TestEqual(TEXT("Every shot is there"), Tour.Num(), Shots.Num()))
	{
		return false;
	}
	TestTrue(TEXT("The focus is on the ground"), Tour[0].FocusStart.Equals(FVector(1000.0, 2000.0, 100.0)));
	// The arm of the match camera adds -70.
	TestEqual(TEXT("Pitch at the start"), Tour[0].PitchStart, 20.f);
	TestEqual(TEXT("Pitch at the end"), Tour[0].PitchEnd, 10.f);
	TestEqual(TEXT("Distance"), Tour[0].ArmLengthEnd, 8000.f);
	TestEqual(TEXT("Caption"), Tour[0].Title.ToString(), Shots[0].Caption);
	TestTrue(TEXT("The fog of war lifts"), Tour[1].RevealRadius >= WorldBuilderIntro::GetSeenRadius(Shots[1].From));
	constexpr float Distance = 10000.f;
	TestTrue(TEXT("A flat view sees farther"), WorldBuilderIntro::GetSeenRadius({FVector2D::ZeroVector, 0.f, -40.f, Distance})
	         > WorldBuilderIntro::GetSeenRadius({FVector2D::ZeroVector, 0.f, -55.f, Distance}));
	return true;
}

#endif
