// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "RTS_Survival/Game/Net/State/RTSNetHostUnits.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"

namespace RTSNetHostUnitRulesTestsPrivate
{
	constexpr double MovingSpeed = 10.0;
	constexpr double FrameSeconds = 0.016;

	struct FMotionResult
	{
		FVector Velocity = FVector::ZeroVector;
		bool bIsTeleport = false;
	};

	/** A pawn that was at the origin one read ago, is MovedCm along X now and reports ReportedSpeed along X. */
	FMotionResult Measure(const double MovedCm, const double Seconds, const double ReportedSpeed, const bool bIsGroundUnit)
	{
		FRTSUnitMoveState State;
		State.Position = FVector(MovedCm, 0.0, 0.0);
		State.Velocity = FVector(ReportedSpeed, 0.0, 0.0);
		FRTSNetMeasuredMotion::Apply(State, FVector::ZeroVector, Seconds, bIsGroundUnit, MovingSpeed);
		FMotionResult Result;
		Result.Velocity = State.Velocity;
		Result.bIsTeleport = State.bIsTeleport;
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMeasuredMotionTest, "RTS.Net.State.HostUnits.MeasuredMotion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMeasuredMotionTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetHostUnitRulesTestsPrivate;
	// A pawn that reports no speed (a train, a kinematic vehicle) and moved 8 cm in a frame drives at 5 m/s.
	FMotionResult Result = Measure(8.0, FrameSeconds, 0.0, true);
	TestTrue(TEXT("a silent pawn's speed is measured"),
	         not Result.bIsTeleport && FMath::IsNearlyEqual(Result.Velocity.X, 500.0, 0.01));
	// Over a long frame the same speed covers more ground: the whole time counts.
	Result = Measure(300.0, 0.6, 0.0, true);
	TestTrue(TEXT("a long frame is a long time to drive in"),
	         not Result.bIsTeleport && FMath::IsNearlyEqual(Result.Velocity.X, 500.0, 0.01));
	Result = Measure(8.0, FrameSeconds, 480.0, true);
	TestTrue(TEXT("a pawn that reports its speed keeps it"), not Result.bIsTeleport && Result.Velocity.X == 480.0);
	Result = Measure(0.1, FrameSeconds, 0.0, true);
	TestTrue(TEXT("a pawn that stands still has no speed"), not Result.bIsTeleport && Result.Velocity.IsZero());

	// Placements: never a speed.
	Result = Measure(600.0, FrameSeconds, 0.0, true);
	TestTrue(TEXT("a jump of six metres in a frame is a placement"), Result.bIsTeleport && Result.Velocity.IsZero());
	Result = Measure(600.0, 0.5, 0.0, true);
	TestTrue(TEXT("a short placement over a long frame is a placement"), Result.bIsTeleport && Result.Velocity.IsZero());
	Result = Measure(600.0, 0.5, 300.0, true);
	TestTrue(TEXT("a jump twice as far as the pawn's own speed covers is a placement"), Result.bIsTeleport);
	Result = Measure(150.0, FrameSeconds, 0.0, true);
	TestTrue(TEXT("a silent pawn faster than any ground unit was placed"), Result.bIsTeleport && Result.Velocity.IsZero());
	// Two reads close together after a long frame: too fast for a drive, too short for a placement.
	Result = Measure(40.0, 0.005, 0.0, true);
	TestTrue(TEXT("a short step at an impossible speed is neither a speed nor a placement"),
	         not Result.bIsTeleport && Result.Velocity.IsZero());
	Result = Measure(40.0, 0.005, 1300.0, true);
	TestTrue(TEXT("a pawn that reports its speed is not measured at all"),
	         not Result.bIsTeleport && Result.Velocity.X == 1300.0);

	// A hitch: the pawn drove on at the speed it reports.
	Result = Measure(600.0, 0.5, 1200.0, true);
	TestTrue(TEXT("a far way at the pawn's own speed is a drive"), not Result.bIsTeleport && Result.Velocity.X == 1200.0);
	Result = Measure(450.0, 0.5, 0.0, true);
	TestTrue(TEXT("a silent pawn below the jump distance is measured"),
	         not Result.bIsTeleport && FMath::IsNearlyEqual(Result.Velocity.X, 900.0, 0.01));

	// Aircraft are not held to the ground speed.
	Result = Measure(400.0, FrameSeconds, 25000.0, false);
	TestTrue(TEXT("an aircraft at 250 m/s flies"), not Result.bIsTeleport && Result.Velocity.X == 25000.0);
	Result = Measure(400.0, FrameSeconds, 0.0, false);
	TestTrue(TEXT("a silent aircraft's speed is measured"),
	         not Result.bIsTeleport && FMath::IsNearlyEqual(Result.Velocity.X, 25000.0, 0.01));
	Result = Measure(6000.0, FrameSeconds, 0.0, false);
	TestTrue(TEXT("an aircraft that is somewhere else was placed"), Result.bIsTeleport && Result.Velocity.IsZero());

	// No time, no measurement.
	Result = Measure(600.0, 0.0, 0.0, true);
	TestTrue(TEXT("nothing is measured over no time"), not Result.bIsTeleport && Result.Velocity.IsZero());
	Result = Measure(600.0, -1.0, 0.0, true);
	TestTrue(TEXT("nothing is measured when the clock went back"), not Result.bIsTeleport && Result.Velocity.IsZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetAttachHoldTest, "RTS.Net.State.HostUnits.AttachHold",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetAttachHoldTest::RunTest(const FString& Parameters)
{
	FRTSNetAttachHold Hold;
	TestFalse(TEXT("a free pawn is moved by keyframes"), Hold.Update(false, 10.0));
	TestTrue(TEXT("an attached pawn is moved by the engine"), Hold.Update(true, 11.0) && Hold.GetIsAttached());
	TestTrue(TEXT("however long it stays attached"), Hold.Update(true, 500.0));
	// It comes loose: the engine must still tell the client so.
	TestTrue(TEXT("the engine keeps the pawn in the frame it came loose"), Hold.Update(false, 500.0));
	TestFalse(TEXT("it counts as loose at once"), Hold.GetIsAttached());
	TestTrue(TEXT("and for the rest of the hold"), Hold.Update(false, 500.99));
	TestFalse(TEXT("after the hold the keyframes have it alone"), Hold.Update(false, 501.0));
	TestFalse(TEXT("and it stays that way"), Hold.Update(false, 900.0));
	// Attached again within a hold, then loose again: the hold starts anew.
	TestTrue(TEXT("attached again"), Hold.Update(true, 901.0));
	TestTrue(TEXT("loose again"), Hold.Update(false, 902.0));
	TestTrue(TEXT("attached within the hold"), Hold.Update(true, 902.5));
	TestTrue(TEXT("loose once more"), Hold.Update(false, 903.0));
	TestTrue(TEXT("the hold counts from the last time it came loose"), Hold.Update(false, 903.9));
	TestFalse(TEXT("and ends a second after it"), Hold.Update(false, 904.0));
	// A clock that goes back ends a hold instead of stretching it.
	TestTrue(TEXT("attached"), Hold.Update(true, 950.0));
	TestTrue(TEXT("loose"), Hold.Update(false, 951.0));
	TestFalse(TEXT("a clock that went back ends the hold"), Hold.Update(false, 940.0));
	return true;
}

#endif
