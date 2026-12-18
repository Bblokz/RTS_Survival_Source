// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the client's view report (RTSNetViewReport.h): what the host makes of a report, what it refuses and
// what it cuts to the game's camera, the view test, the packing of the angles, and the two rate rules.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetViewReport.h"

namespace RTSNetViewReportTestsPrivate
{
	const FVector BoxMin(-100000.0, -100000.0, -1000.0);
	const FVector BoxMax(100000.0, 100000.0, 50000.0);
	constexpr double GroundZ = 0.0;

	/** A camera 3000 cm above the origin that looks along +X and 60 degrees down: inside the game camera's limits. */
	FRTSNetViewReport MakeReport()
	{
		FRTSNetViewReport Report;
		Report.Location = FVector(0.0, 0.0, 3000.0);
		Report.YawDegrees = 0.f;
		Report.PitchDegrees = -60.f;
		Report.FovDegrees = 90.f;
		return Report;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetViewReportContainmentTest, "RTS.Net.State.ViewReport.Containment",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetViewReportContainmentTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetViewReportTestsPrivate;
	FRTSPlayerView View;
	FRTSNetViewReport Used;
	TestTrue(TEXT("a plain report gives a view"), FRTSNetViewRule::TryMakeView(MakeReport(), BoxMin, BoxMax, GroundZ, Used, View));
	TestTrue(TEXT("the view stands where the camera stands"), View.Location.Equals(FVector(0.0, 0.0, 3000.0)));
	TestTrue(TEXT("it looks along +X and down"), View.Forward.Equals(FVector(0.5, 0.0, -0.866), 0.001));
	TestEqual(TEXT("half of 90 degrees"), View.CosHalfFov, 0.7071f, 0.001f);
	// The ground point the camera looks at, and points 40 and 50 degrees off the line of sight.
	TestTrue(TEXT("the point looked at is in view"), FRTSNetViewRule::GetIsInView(View, FVector(1732.0, 0.0, 0.0)));
	TestTrue(TEXT("40 degrees to the side is in view"), FRTSNetViewRule::GetIsInView(View, FVector(1732.0, 2900.0, 0.0)));
	TestFalse(TEXT("50 degrees to the side is not"), FRTSNetViewRule::GetIsInView(View, FVector(1732.0, 4150.0, 0.0)));
	TestFalse(TEXT("behind the camera is not"), FRTSNetViewRule::GetIsInView(View, FVector(-3000.0, 0.0, 0.0)));
	TestTrue(TEXT("far along the line of sight is in view: the cone has no end"),
	         FRTSNetViewRule::GetIsInView(View, FVector(34640.0, 0.0, -57000.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetViewReportValidationTest, "RTS.Net.State.ViewReport.Validation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetViewReportValidationTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetViewReportTestsPrivate;
	FRTSPlayerView View;
	FRTSNetViewReport Used;
	FRTSNetViewReport Wide = MakeReport();
	Wide.FovDegrees = 255.f;
	Wide.PitchDegrees = -40.f;
	TestTrue(TEXT("a view claimed too wide is taken"), FRTSNetViewRule::TryMakeView(Wide, BoxMin, BoxMax, GroundZ, Used, View));
	TestEqual(TEXT("and cut to the widest allowed"), View.CosHalfFov,
	          FMath::Cos(FMath::DegreesToRadians(FRTSNetViewRule::MaxFovDegrees * 0.5f)), 0.0001f);
	TestEqual(TEXT("and tilted down until its upper edge is below the horizon"), Used.PitchDegrees,
	          -(FRTSNetViewRule::MaxFovDegrees * 0.5f + FRTSNetViewRule::MinDegreesBelowHorizon), 0.001f);
	TestFalse(TEXT("so a point level with the camera, straight ahead, is not in it"),
	          FRTSNetViewRule::GetIsInView(View, FVector(50000.0, 0.0, 3000.0)));

	TestTrue(TEXT("a view inside the game camera's limits is used as it came"),
	         FRTSNetViewRule::TryMakeView(MakeReport(), BoxMin, BoxMax, GroundZ, Used, View)
	         && Used.Location.Equals(MakeReport().Location) && Used.PitchDegrees == -60.f && Used.FovDegrees == 90.f);
	FRTSNetViewReport High = MakeReport();
	High.Location.Z = 40000.0;
	TestTrue(TEXT("a camera claimed far above the ground is taken"),
	         FRTSNetViewRule::TryMakeView(High, BoxMin, BoxMax, GroundZ, Used, View));
	TestEqual(TEXT("and lowered to the greatest height of the game's camera"), View.Location.Z,
	          FRTSNetViewRule::MaxHeightAboveGroundCm, 0.001);
	TestTrue(TEXT("the height counts from the ground under the camera: on a hill the same camera is not lowered"),
	         FRTSNetViewRule::TryMakeView(High, BoxMin, BoxMax, 35000.0, Used, View) && View.Location.Z == 40000.0);
	FRTSNetViewReport Level = MakeReport();
	Level.PitchDegrees = 0.f;
	TestTrue(TEXT("a view claimed level with the horizon is taken"),
	         FRTSNetViewRule::TryMakeView(Level, BoxMin, BoxMax, GroundZ, Used, View));
	TestEqual(TEXT("and tilted down: half its 90 degrees and the margin"), Used.PitchDegrees, -50.f, 0.001f);
	// The far edge of the ground such a view covers: height / tan(margin below the horizon).
	const double FarEdgeCm = 3000.0 / FMath::Tan(FMath::DegreesToRadians(FRTSNetViewRule::MinDegreesBelowHorizon));
	TestTrue(TEXT("ground short of the far edge is in the cut view"),
	         FRTSNetViewRule::GetIsInView(View, FVector(FarEdgeCm - 500.0, 0.0, 0.0)));
	TestFalse(TEXT("ground beyond the far edge is not"),
	          FRTSNetViewRule::GetIsInView(View, FVector(FarEdgeCm + 500.0, 0.0, 0.0)));
	FRTSNetViewReport Upward = MakeReport();
	Upward.PitchDegrees = 120.f;
	TestTrue(TEXT("a view claimed upward or over the top is cut to the flattest tilt too"),
	         FRTSNetViewRule::TryMakeView(Upward, BoxMin, BoxMax, GroundZ, Used, View) && Used.PitchDegrees == -50.f);
	FRTSNetViewReport Narrow = MakeReport();
	Narrow.FovDegrees = 0.f;
	TestTrue(TEXT("a view of no width is widened to the narrowest allowed"),
	         FRTSNetViewRule::TryMakeView(Narrow, BoxMin, BoxMax, GroundZ, Used, View)
	         && FMath::IsNearlyEqual(View.CosHalfFov,
	                                 FMath::Cos(FMath::DegreesToRadians(FRTSNetViewRule::MinFovDegrees * 0.5f)), 0.0001f));

	FRTSNetViewReport Outside = MakeReport();
	Outside.Location.X = BoxMax.X + 1.0;
	TestFalse(TEXT("a camera outside the world box is refused"), FRTSNetViewRule::TryMakeView(Outside, BoxMin, BoxMax, GroundZ, Used, View));
	Outside = MakeReport();
	Outside.Location.Z = BoxMax.Z + 1.0;
	TestFalse(TEXT("a camera above the world box is refused"), FRTSNetViewRule::TryMakeView(Outside, BoxMin, BoxMax, GroundZ, Used, View));
	FRTSNetViewReport NotANumber = MakeReport();
	NotANumber.Location.Y = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("a place that is no number is refused"), FRTSNetViewRule::TryMakeView(NotANumber, BoxMin, BoxMax, GroundZ, Used, View));
	NotANumber = MakeReport();
	NotANumber.YawDegrees = std::numeric_limits<float>::infinity();
	TestFalse(TEXT("an endless angle is refused"), FRTSNetViewRule::TryMakeView(NotANumber, BoxMin, BoxMax, GroundZ, Used, View));

	TestEqual(TEXT("an angle there and back"), FRTSNetViewRule::UnpackAngle(FRTSNetViewRule::PackAngle(-60.f)), -60.f, 0.01f);
	TestEqual(TEXT("an angle past half a turn comes back wrapped"),
	          FRTSNetViewRule::UnpackAngle(FRTSNetViewRule::PackAngle(270.f)), -90.f, 0.01f);
	TestEqual(TEXT("half a turn stays inside 16 bits"),
	          FMath::Abs(FRTSNetViewRule::UnpackAngle(FRTSNetViewRule::PackAngle(180.f))), 180.f, 0.01f);
	TestEqual(TEXT("a field of view beyond a byte is capped"), static_cast<int32>(FRTSNetViewRule::PackFov(400.f)), 255);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetViewReportRateTest, "RTS.Net.State.ViewReport.Rates",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetViewReportRateTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetViewReportTestsPrivate;
	const FRTSNetViewReport Last = MakeReport();
	TestTrue(TEXT("the first view is sent at once"), FRTSNetViewRule::GetIsSendDue(Last, Last, false, 0.0));
	TestFalse(TEXT("a standing camera waits for its interval"), FRTSNetViewRule::GetIsSendDue(Last, Last, true, 0.2));
	TestTrue(TEXT("and is sent again after it"), FRTSNetViewRule::GetIsSendDue(Last, Last, true, 0.25));
	FRTSNetViewReport Moved = Last;
	Moved.Location.X += 600.0;
	TestTrue(TEXT("a large move is sent sooner"), FRTSNetViewRule::GetIsSendDue(Moved, Last, true, 0.12));
	TestFalse(TEXT("but not sooner than the shortest interval"), FRTSNetViewRule::GetIsSendDue(Moved, Last, true, 0.05));
	Moved = Last;
	Moved.Location.X += 400.0;
	TestFalse(TEXT("a small move waits"), FRTSNetViewRule::GetIsSendDue(Moved, Last, true, 0.12));
	FRTSNetViewReport Turned = Last;
	Turned.YawDegrees = 176.f;
	FRTSNetViewReport TurnedOn = Last;
	TurnedOn.YawDegrees = -178.f;
	TestTrue(TEXT("a turn across half a turn is measured the short way: 6 degrees is large"),
	         FRTSNetViewRule::GetIsSendDue(TurnedOn, Turned, true, 0.12));
	TurnedOn.YawDegrees = 179.f;
	TestFalse(TEXT("3 degrees is not"), FRTSNetViewRule::GetIsSendDue(TurnedOn, Turned, true, 0.12));

	TestTrue(TEXT("the host takes the first report"), FRTSNetViewRule::GetIsAcceptDue(false, 0.0));
	TestFalse(TEXT("one that follows too soon is dropped"), FRTSNetViewRule::GetIsAcceptDue(true, 0.05));
	TestTrue(TEXT("one at the client's fastest rate is taken"), FRTSNetViewRule::GetIsAcceptDue(true, 0.1));
	return true;
}

#endif
