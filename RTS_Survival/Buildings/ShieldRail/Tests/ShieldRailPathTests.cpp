// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "ShieldRailTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSmoothLineTest, "RTS.ShieldRail.Paths.SmoothLine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSmoothLineTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	TArray<FVector2D> Line;
	for (int32 PointIndex = 0; PointIndex < 80; ++PointIndex)
	{
		// A wave with a shaky hand.
		const double X = PointIndex * 150.0;
		Line.Add(FVector2D(X, 1500.0 * FMath::Sin(X / 1800.0) + (PointIndex % 3 - 1) * 40.0));
	}
	FShieldRailCurve Curve;
	TArray<FShieldRailFailure> Failures;
	TestTrue(TEXT("There is a curve"),
	         ShieldRailPaths::MakeSmoothCurve(Line, FShieldRailSmoothing(), Curve, Failures));
	TestTrue(TEXT("Nothing is refused"), Failures.IsEmpty());
	TestTrue(TEXT("It has no kinks"), GetIsSmooth(Curve));
	TestTrue(TEXT("No bend is too tight"), Curve.GetSmallestRadius() >= ShieldRailKit::SmallestRadius * 0.995);
	TestTrue(TEXT("It starts at the start"), FVector2D::Distance(Curve.GetPoint(0.0), Line[0]) < 1.0);
	TestTrue(TEXT("It ends at the end"), FVector2D::Distance(Curve.GetPoint(Curve.GetLength()), Line.Last()) < 1.0);
	FShieldRailCurve Again;
	ShieldRailPaths::MakeSmoothCurve(Line, FShieldRailSmoothing(), Again, Failures);
	TestTrue(TEXT("The same line gives the same curve"),
	         Again.Segments.Num() == Curve.Segments.Num() && Again.GetLength() == Curve.GetLength());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTurnsTest, "RTS.ShieldRail.Paths.TightAndShort",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTurnsTest::RunTest(const FString& Parameters)
{
	const auto MakeTurnBack = [](const double Width)
	{
		return TArray<FVector2D>({
			FVector2D(0.0, 0.0), FVector2D(3000.0, 0.0), FVector2D(3000.0, Width), FVector2D(0.0, Width)
		});
	};
	FShieldRailSmoothing Smoothing;
	Smoothing.StartYaw = 0.0;
	Smoothing.EndYaw = UE_DOUBLE_PI;
	FShieldRailCurve Curve;
	TArray<FShieldRailFailure> Failures;
	ShieldRailPaths::MakeSmoothCurve(MakeTurnBack(3000.0), Smoothing, Curve, Failures);
	TestTrue(TEXT("Turning back over 30 metres fits"), Failures.IsEmpty());
	ShieldRailPaths::MakeSmoothCurve(MakeTurnBack(1500.0), Smoothing, Curve, Failures);
	TestTrue(TEXT("Turning back over 15 metres is too tight"),
	         not Failures.IsEmpty() && Failures[0].Reason == EShieldRailRefusal::TooTight);
	TestTrue(TEXT("The part that is too tight lies on the curve"),
	         not Failures.IsEmpty() && Failures[0].EndDistance <= Curve.GetLength() + 1.0);
	Failures.Reset();
	const bool bHasCurve = ShieldRailPaths::MakeSmoothCurve(
		{FVector2D(0.0, 0.0), FVector2D(200.0, 0.0)}, FShieldRailSmoothing(), Curve, Failures);
	TestFalse(TEXT("Two metres gives no curve"), bHasCurve);
	TestTrue(TEXT("Because it is too short"),
	         Failures.Num() == 1 && Failures[0].Reason == EShieldRailRefusal::TooShort);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailFixedDirectionsTest, "RTS.ShieldRail.Paths.FixedDirections",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailFixedDirectionsTest::RunTest(const FString& Parameters)
{
	FShieldRailSmoothing Smoothing;
	Smoothing.StartYaw = 0.0;
	Smoothing.EndYaw = 0.0;
	FShieldRailCurve Curve;
	TArray<FShieldRailFailure> Failures;
	ShieldRailPaths::MakeSmoothCurve({FVector2D(0.0, 0.0), FVector2D(6000.0, 2500.0)}, Smoothing, Curve, Failures);
	TestTrue(TEXT("Both bends fit"), Failures.IsEmpty());
	TestTrue(TEXT("It leaves as asked"), FMath::Abs(ShieldRailMath::WrapAngle(Curve.GetYawAt(0.0))) < 0.001);
	TestTrue(TEXT("It arrives as asked"),
	         FMath::Abs(ShieldRailMath::WrapAngle(Curve.GetYawAt(Curve.GetLength()))) < 0.001);
	TestTrue(TEXT("It has no kinks"), ShieldRailTestHelpers::GetIsSmooth(Curve));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailBlockedAndSteepTest, "RTS.ShieldRail.Paths.BlockedAndSteep",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailBlockedAndSteepTest::RunTest(const FString& Parameters)
{
	FShieldRailCurve Curve = FShieldRailCurve::MakeStraight(FVector2D(0.0, 0.0), FVector2D(8000.0, 0.0));
	TArray<FShieldRailFailure> Failures;
	const FShieldRailObstacle Box = FShieldRailObstacle::MakeBox(FVector2D(3300.0, 150.0), 0.0, FVector2D(300.0, 550.0));
	ShieldRailPaths::FindBlockedParts(Curve, {Box}, ShieldRailKit::BedHalfWidthAtGround, Failures);
	TestEqual(TEXT("One part is blocked"), Failures.Num(), 1);
	TestTrue(TEXT("The blocked part covers the box and the width of the track"),
	         Failures.Num() == 1 && Failures[0].StartDistance <= 2700.0 && Failures[0].EndDistance >= 3900.0);
	TestTrue(TEXT("And not much more"),
	         Failures.Num() == 1 && Failures[0].StartDistance > 2450.0 && Failures[0].EndDistance < 4150.0);

	FShieldRailTerrain Hill;
	Hill.GroundHeight = [](const FVector2D& Point) { return FMath::Max(0.0, 300.0 - FMath::Abs(Point.X - 4000.0) * 0.2); };
	Failures.Reset();
	ShieldRailPaths::SetHeights(Hill, 0.0, 0.0, Curve, Failures);
	TestTrue(TEXT("A hill of three metres can be climbed"), Failures.IsEmpty());
	TestTrue(TEXT("Never steeper than allowed"), ShieldRailTestHelpers::GetSteepestDegrees(Curve) <= 6.01);
	TestTrue(TEXT("Never under the ground"), not Curve.Knots.ContainsByPredicate([](const FShieldRailHeightKnot& Knot)
	{
		return Knot.Height < Knot.Ground - 0.01;
	}));

	FShieldRailTerrain Cliff;
	Cliff.GroundHeight = [](const FVector2D& Point) { return Point.X > 4000.0 ? 1500.0 : 0.0; };
	Failures.Reset();
	ShieldRailPaths::SetHeights(Cliff, TOptional<double>(), TOptional<double>(), Curve, Failures);
	TestTrue(TEXT("A cliff of 15 metres is too steep"),
	         not Failures.IsEmpty() && Failures[0].Reason == EShieldRailRefusal::TooSteep);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailDraggedTrackTest, "RTS.ShieldRail.Paths.DraggedTrack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailDraggedTrackTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	constexpr double SnapDistance = 1500.0;
	FShieldRailNetwork Network;
	const int32 MainId = AddStraight(Network, FVector2D(-5000.0, 0.0), FVector2D(5000.0, 0.0));
	const FShieldRailTerrain Terrain;
	const FShieldRailTrackPlan Square = ShieldRailPaths::PlanDraggedTrack(
		Network, {FVector2D(0.0, 4000.0), FVector2D(0.0, 60.0)}, Terrain, SnapDistance);
	TestTrue(TEXT("Dragging onto the middle of a track joins it"),
	         Square.GetIsAllowed() && Square.EndJoin.TrackId == MainId);
	TestTrue(TEXT("Right where it was dragged to"), FMath::IsNearlyEqual(Square.EndJoin.TrackDistance, 5000.0, 1.0));
	TestTrue(TEXT("The other end stays free"), not Square.StartJoin.GetIsJoined());

	const FShieldRailTrackPlan NearEnd = ShieldRailPaths::PlanDraggedTrack(
		Network, {FVector2D(-4400.0, 4000.0), FVector2D(-4400.0, 0.0)}, Terrain, SnapDistance);
	TestTrue(TEXT("Near a dead end the join slides along the track"),
	         NearEnd.GetIsAllowed() && FMath::IsNearlyEqual(NearEnd.EndJoin.TrackDistance, 1300.0, 5.0));

	const FShieldRailTrackPlan GoesOn = ShieldRailPaths::PlanDraggedTrack(
		Network, {FVector2D(5050.0, 50.0), FVector2D(9500.0, 1500.0)}, Terrain, SnapDistance);
	TestTrue(TEXT("Dragging from an open end goes on from it"),
	         GoesOn.GetIsAllowed() && GoesOn.StartJoin.Kind == EShieldRailJoinKind::Node);
	TestTrue(TEXT("In its direction"), FMath::Abs(GoesOn.Curve.GetYawAt(0.0)) < 0.001);

	FShieldRailNetwork ShortNetwork;
	AddStraight(ShortNetwork, FVector2D(-1000.0, 0.0), FVector2D(1000.0, 0.0));
	const FShieldRailTrackPlan NoRoom = ShieldRailPaths::PlanDraggedTrack(
		ShortNetwork, {FVector2D(0.0, 4000.0), FVector2D(0.0, 0.0)}, Terrain, SnapDistance);
	TestTrue(TEXT("Twenty metres of track has no room for a square join"),
	         NoRoom.Refusal == EShieldRailRefusal::NoRoomForJunction);
	TestTrue(TEXT("The refused track can still be shown"), not NoRoom.Curve.Segments.IsEmpty());
	return true;
}

#endif
