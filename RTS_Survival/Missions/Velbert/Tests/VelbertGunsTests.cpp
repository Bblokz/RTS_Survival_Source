// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsRules.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertShellMarks.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VelbertGunsTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double ShellSeconds = 6.0;
	constexpr double Apex = 7500.0;

	const TArray<FVector2D> Bend = {FVector2D(0.0, 0.0), FVector2D(20000.0, 0.0), FVector2D(20000.0, 20000.0)};
	const TArray<FVector> Way = {FVector(0.0, 0.0, 0.0), FVector(1000.0, 0.0, 0.0), FVector(1000.0, 3000.0, 0.0)};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGunsThrowTest, "RTS.Velbert.Guns.ShellReaches", VelbertGunsTestsPrivate::Flags)
bool FVelbertGunsThrowTest::RunTest(const FString& Parameters)
{
	using namespace VelbertGunsTestsPrivate;
	const FVector Gun(-17600.0, 25400.0, 900.0);
	// The furthest shot of the map, then uphill, downhill and a very near one.
	const TArray<FVector> Offsets = {FVector(30500.0, 0.0, 0.0), FVector(0.0, -30500.0, 2500.0), FVector(-12000.0, 9000.0, -2500.0),
	                                 FVector(300.0, 0.0, 0.0)};
	for (const FVector& Offset : Offsets)
	{
		const FVelbertShellThrow Throw = VelbertGunsRules::SolveThrow(Gun, Gun + Offset, ShellSeconds, Apex);
		const FVector End = VelbertGunsRules::GetPlaceOfShell(Gun, Throw, ShellSeconds);
		const FVector Middle = VelbertGunsRules::GetPlaceOfShell(Gun, Throw, 0.5 * ShellSeconds);
		TestEqual(TEXT("The shell is at its target after the flight time"), End, Gun + Offset, 1.0f);
		TestEqual(TEXT("The arc is as high as asked"), Middle.Z, Gun.Z + 0.5 * Offset.Z + Apex, 1.0);
		TestTrue(TEXT("It comes down from above"), Throw.Velocity.Z - Throw.Gravity * ShellSeconds < 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGunsScatterTest, "RTS.Velbert.Guns.Scatter", VelbertGunsTestsPrivate::Flags)
bool FVelbertGunsScatterTest::RunTest(const FString& Parameters)
{
	constexpr double Spread = 1800.0;
	constexpr int32 Rolls = 10;
	int32 Inner = 0;
	for (int32 Angle = 0; Angle < Rolls; ++Angle)
	{
		for (int32 Distance = 0; Distance <= Rolls; ++Distance)
		{
			const FVector2D Offset = VelbertGunsRules::GetScatter(Angle / 10.0, Distance / 10.0, Spread);
			TestTrue(TEXT("Every shell falls inside the circle"), Offset.Size() <= Spread + 1.0);
			Inner += Offset.Size() < 0.5 * Spread ? 1 : 0;
		}
	}
	// The inner half of the radius is a quarter of the area: rolls 0, 0.1 and 0.2.
	TestEqual(TEXT("The shells do not pile up in the middle"), Inner, 3 * Rolls);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGunsShareTest, "RTS.Velbert.Guns.ShellsShared", VelbertGunsTestsPrivate::Flags)
bool FVelbertGunsShareTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("First shell, first gun"), VelbertGunsRules::GetGunOfShell(0, 3), 0);
	TestEqual(TEXT("Fourth shell, first gun again"), VelbertGunsRules::GetGunOfShell(3, 3), 0);
	TestEqual(TEXT("Second shell, second gun"), VelbertGunsRules::GetGunOfShell(1, 3), 1);
	TestEqual(TEXT("No gun, no shell"), VelbertGunsRules::GetGunOfShell(0, 0), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGunsRowTest, "RTS.Velbert.Guns.Row", VelbertGunsTestsPrivate::Flags)
bool FVelbertGunsRowTest::RunTest(const FString& Parameters)
{
	const FVector Left = VelbertGunsRules::GetRowOffset(0, 2, 1300.0, 0.0);
	const FVector Right = VelbertGunsRules::GetRowOffset(1, 2, 1300.0, 0.0);
	TestEqual(TEXT("Guns that look north stand west and east of the middle"), Left, FVector(0.0, -650.0, 0.0), 0.1f);
	TestEqual(TEXT("The row is centred"), Left + Right, FVector::ZeroVector, 0.1f);
	TestEqual(TEXT("One gun stands in the middle"), VelbertGunsRules::GetRowOffset(0, 1, 1300.0, 45.0), FVector::ZeroVector, 0.1f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGunsWayTest, "RTS.Velbert.Guns.Way", VelbertGunsTestsPrivate::Flags)
bool FVelbertGunsWayTest::RunTest(const FString& Parameters)
{
	using namespace VelbertGunsTestsPrivate;
	TestEqual(TEXT("A near point is passed"), VelbertGunsRules::PassPoints(FVector(100.0, 0.0, 0.0), Way, 0, 500.0), 1);
	TestEqual(TEXT("A far point is not"), VelbertGunsRules::PassPoints(FVector(100.0, 0.0, 0.0), Way, 1, 500.0), 1);
	TestEqual(TEXT("The last point is never passed"), VelbertGunsRules::PassPoints(Way.Last(), Way, 2, 500.0), 2);
	const TArray<int32> Mouths = {0};
	TestEqual(TEXT("The mouth of a lane is not passed from the side"),
	          VelbertGunsRules::PassPoints(FVector(100.0, 0.0, 0.0), Way, 0, 500.0, Mouths, 50.0), 0);
	TestEqual(TEXT("It is passed on the spot"), VelbertGunsRules::PassPoints(FVector(40.0, 0.0, 0.0), Way, 0, 500.0, Mouths, 50.0), 1);
	TestEqual(TEXT("Aside in the lane"), VelbertGunsRules::GetOffLane(FVector(1000.0, 60.0, 0.0), FVector::ZeroVector, 1800.0), 60.0);
	TestEqual(TEXT("South of the pad is no lane"), VelbertGunsRules::GetOffLane(FVector(-1000.0, 0.0, 0.0), FVector::ZeroVector, 1800.0), -1.0);
	TestTrue(TEXT("A gun that stops at the mouth of its lane has not arrived"), VelbertGunsRules::GetStoppedRadius(1200.0, 1800.0, true) < 1800.0);
	TestEqual(TEXT("Without a lane a stop near the post is enough"), VelbertGunsRules::GetStoppedRadius(1200.0, 1800.0, false), 2400.0);
	TestEqual(TEXT("Road that is left"), VelbertGunsRules::GetRemaining(FVector(500.0, 0.0, 0.0), Way, 1), 3500.0, 0.1);

	int32 Next = INDEX_NONE;
	TestEqual(TEXT("Half of the way"), VelbertGunsRules::GetPlaceOnWay(Way, 0.5, Next), FVector(1000.0, 1000.0, 0.0), 0.1f);
	TestEqual(TEXT("The point after it"), Next, 2);
	TestEqual(TEXT("The whole way"), VelbertGunsRules::GetPlaceOnWay(Way, 1.0, Next), Way.Last(), 0.1f);
	TestEqual(TEXT("No way"), VelbertGunsRules::GetPlaceOnWay({}, 0.5, Next), FVector::ZeroVector, 0.1f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGunsSlopeTest, "RTS.Velbert.Guns.RingOnSlope", VelbertGunsTestsPrivate::Flags)
bool FVelbertGunsSlopeTest::RunTest(const FString& Parameters)
{
	constexpr double Slope = 0.2;
	TArray<FVector> Rim;
	for (int32 Point = 0; Point < 8; ++Point)
	{
		const FVector Way = FRotator(0.0, 45.0 * Point, 0.0).Vector() * 2000.0;
		Rim.Add(FVector(Way.X, Way.Y, Way.X * Slope));
	}
	const FVelbertSlope Hill = VelbertGunsRules::FitSlope(FVector::ZeroVector, Rim);
	TestEqual(TEXT("The ring leans with the hill"), Hill.Normal, FVector(-Slope, 0.0, 1.0).GetSafeNormal(), 0.001f);
	TestEqual(TEXT("Nothing sticks out of an even hill"), Hill.HighestBump, 0.0, 0.1);
	Rim[2].Z += 300.0;
	TestTrue(TEXT("A bump lifts the ring"), VelbertGunsRules::FitSlope(FVector::ZeroVector, Rim).HighestBump > 100.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGunsRingTest, "RTS.Velbert.Guns.RingOnGround", VelbertGunsTestsPrivate::Flags)
bool FVelbertGunsRingTest::RunTest(const FString& Parameters)
{
	constexpr double Radius = 2500.0;
	static constexpr double CliffCm = 900.0;
	static constexpr double RimX = 730.0;
	const auto GetGround = [](const FVector2D& Spot) { return Spot.X > RimX ? CliffCm : 0.1 * Spot.Y; };
	const FVelbertRingMesh Mesh = VelbertShellRing::BuildMesh(Radius, GetGround);
	double MostOff = 0.0;
	double Outermost = 0.0;
	double NearestAbove = Radius;
	double NearestBelow = Radius;
	for (int32 Index = 0; Index < Mesh.Vertices.Num(); ++Index)
	{
		const FVector& Point = Mesh.Vertices[Index];
		MostOff = FMath::Max(MostOff, FMath::Abs(Point.Z - GetGround(FVector2D(Point))));
		Outermost = FMath::Max(Outermost, Mesh.UVs[Index].Size());
		double& Nearest = Point.X > RimX ? NearestAbove : NearestBelow;
		Nearest = FMath::Min(Nearest, FMath::Abs(Point.X - RimX));
	}
	TestTrue(TEXT("Every point lies just above the ground"), MostOff < 20.0);
	TestTrue(TEXT("The mesh ends just outside the ring"), Outermost > 1.0 && Outermost < 1.02);
	TestTrue(TEXT("The ring goes down close to the rock face"), NearestAbove < 5.0 && NearestBelow < 5.0);
	TestTrue(TEXT("The edge is marked"), Mesh.Colours.ContainsByPredicate([](const FColor& Colour) { return Colour.R > 0; }));
	TestTrue(TEXT("One height per point is cheap enough"), Mesh.Vertices.Num() < 2500);
	bool bAreInside = Mesh.Triangles.Num() > 0 && Mesh.Triangles.Num() % 3 == 0;
	for (const int32 Corner : Mesh.Triangles)
	{
		bAreInside &= Mesh.Vertices.IsValidIndex(Corner);
	}
	TestTrue(TEXT("Every triangle has its corners"), bAreInside);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertGunsRingClockTest, "RTS.Velbert.Guns.RingClock", VelbertGunsTestsPrivate::Flags)
bool FVelbertGunsRingClockTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Dark when the guns take aim"), VelbertShellRing::GetLitShare(26.f, 26.f), 0.f);
	TestEqual(TEXT("Half way"), VelbertShellRing::GetLitShare(13.f, 26.f), 0.5f);
	TestEqual(TEXT("Full when the first shell lands"), VelbertShellRing::GetLitShare(0.f, 26.f), 1.f);
	TestEqual(TEXT("Never less than nothing"), VelbertShellRing::GetLitShare(40.f, 26.f), 0.f);
	TestEqual(TEXT("Without a time it is full"), VelbertShellRing::GetLitShare(5.f, 0.f), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertSpotterLineTest, "RTS.Velbert.Spotter.Line", VelbertGunsTestsPrivate::Flags)
bool FVelbertSpotterLineTest::RunTest(const FString& Parameters)
{
	using namespace VelbertGunsTestsPrivate;
	TestEqual(TEXT("It comes from outside"), FVector(VelbertGunsRules::GetPointAlong(Bend, -5000.0), 0.0), FVector(-5000.0, 0.0, 0.0), 0.1f);
	TestEqual(TEXT("After the corner"), FVector(VelbertGunsRules::GetPointAlong(Bend, 25000.0), 0.0), FVector(20000.0, 5000.0, 0.0), 0.1f);
	TestEqual(TEXT("It leaves straight on"), FVector(VelbertGunsRules::GetPointAlong(Bend, 45000.0), 0.0),
	          FVector(20000.0, 25000.0, 0.0), 0.1f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertSpotterPoseTest, "RTS.Velbert.Spotter.Bend", VelbertGunsTestsPrivate::Flags)
bool FVelbertSpotterPoseTest::RunTest(const FString& Parameters)
{
	using namespace VelbertGunsTestsPrivate;
	constexpr double Round = 6000.0;
	constexpr double MostRoll = 30.0;
	constexpr double Step = 100.0;
	const FVelbertPlanePose Straight = VelbertGunsRules::GetPlanePose(Bend, 5000.0, Round, MostRoll);
	TestEqual(TEXT("Level on the straight"), Straight.Roll, 0.0, 0.01);
	const FVelbertPlanePose Corner = VelbertGunsRules::GetPlanePose(Bend, 20000.0, Round, MostRoll);
	TestEqual(TEXT("From north to east it leans to the right"), Corner.Roll, MostRoll, 0.01);
	TestEqual(TEXT("Half turned in the corner"), Corner.Yaw, 45.0, 0.01);

	FVelbertPlanePose Last = VelbertGunsRules::GetPlanePose(Bend, -10000.0, Round, MostRoll);
	for (double Along = -10000.0 + Step; Along < 50000.0; Along += Step)
	{
		const FVelbertPlanePose Pose = VelbertGunsRules::GetPlanePose(Bend, Along, Round, MostRoll);
		const bool bIsSmooth = FVector2D::Distance(Pose.Place, Last.Place) <= Step * 1.01
			&& FMath::Abs(FMath::FindDeltaAngleDegrees(Pose.Yaw, Last.Yaw)) < 3.0 && FMath::Abs(Pose.Roll - Last.Roll) < 3.0;
		TestTrue(TEXT("No jump between two pictures"), bIsSmooth);
		Last = Pose;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertSpotterTrackTest, "RTS.Velbert.Spotter.Track", VelbertGunsTestsPrivate::Flags)
bool FVelbertSpotterTrackTest::RunTest(const FString& Parameters)
{
	constexpr double Cms = 4500.0;
	constexpr double Frame = 1.0 / 60.0;
	FVelbertPlaneTrack Track;
	double Real = 1000.0;
	double Slowest = Cms;
	// The rules move in quarters of a second; the picture starts 10 m behind.
	for (int32 Step = 0; Step < 40; ++Step)
	{
		Track.Correct(Real, Cms);
		for (int32 Picture = 0; Picture < 15; ++Picture)
		{
			const double Before = Track.AlongCm;
			Track.Fly(Frame, Cms);
			Slowest = FMath::Min(Slowest, (Track.AlongCm - Before) / Frame);
		}
		Real += Cms * 0.25;
	}
	TestEqual(TEXT("The picture catches up"), Track.AlongCm, Real, 50.0);
	TestTrue(TEXT("It never stops or flies back"), Slowest > 0.5 * Cms);
	Track.Correct(Real + 30000.0, Cms);
	TestEqual(TEXT("A jump of the clock is followed at once"), Track.AlongCm, Real + 30000.0, 0.1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertSpotterHeightTest, "RTS.Velbert.Spotter.Height", VelbertGunsTestsPrivate::Flags)
bool FVelbertSpotterHeightTest::RunTest(const FString& Parameters)
{
	const TArray<double> Heights = {0.0, 300.0, 0.0};
	TestEqual(TEXT("A roof is smoothed away"), VelbertGunsRules::Smooth(Heights, 1)[1], 100.0, 0.01);
	TestEqual(TEXT("Between two looks"), VelbertGunsRules::GetHeightAt(Heights, 1000.0, 500.0), 150.0, 0.01);
	TestEqual(TEXT("Outside the line"), VelbertGunsRules::GetHeightAt(Heights, 1000.0, -9000.0), 0.0, 0.01);
	TestEqual(TEXT("No ground known"), VelbertGunsRules::GetHeightAt({}, 1000.0, 0.0), 0.0, 0.01);
	return true;
}

#endif
