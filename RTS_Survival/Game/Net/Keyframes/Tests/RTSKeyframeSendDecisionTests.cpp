// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSKeyframeSendRules: when the host sends a prediction for a unit and what the prediction holds.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSKeyframeSendDecisionTestsPrivate
{
	constexpr double HostTickSeconds = 0.1;
	constexpr double Tolerance = 0.001;
	constexpr double SpeedCmPerSecond = 300.0;
	const FVector Start(1000.0, 2000.0, 0.0);
	const FVector AlongX(SpeedCmPerSecond, 0.0, 0.0);

	/** A unit that drives straight along X from Start at the test speed, facing along X. */
	FRTSUnitMoveState MakeDrivingState(const double TimeSeconds)
	{
		return RTSKeyframeTestHelpers::MakeUnitState(TimeSeconds, Start + AlongX * TimeSeconds, 0.f, AlongX);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendAsPredictedTest, "RTS.Net.Keyframes.SendDecision.AsPredictedSendsNothing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendAsPredictedTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendDecisionTestsPrivate;
	// One path segment of 900 cm: three seconds at the test speed, inside one prediction.
	constexpr double SegmentLengthCm = 900.0;
	constexpr int32 NumTicks = 60;
	const TArray<FVector> Path = {Start + FVector(SegmentLengthCm, 0.0, 0.0)};
	FTestHostSender Host;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = Tick * HostTickSeconds;
		const double Travelled = FMath::Min(SpeedCmPerSecond * Time, SegmentLengthCm);
		const bool bArrived = Travelled >= SegmentLengthCm;
		FRTSUnitMoveState State = MakeUnitState(Time, Start + FVector(Travelled, 0.0, 0.0), 0.f,
		                                        bArrived ? FVector::ZeroVector : AlongX);
		State.PathPointsAhead = bArrived ? TConstArrayView<FVector>() : TConstArrayView<FVector>(Path);
		State.PathSpeedCmPerSecond = static_cast<float>(SpeedCmPerSecond);
		const bool bSent = Host.Tick(State);
		if (bSent != (Tick == 0))
		{
			AddError(FString::Printf(TEXT("Tick %d: a unit that moves as predicted sends only on its first tick"),
			                         Tick));
		}
	}
	TestEqual(TEXT("The whole segment, the arrival and the wait after it cost one send"), Host.NumSends, 1);
	TestEqual(TEXT("The one send is two keyframes: now and the arrival"), Host.NumKeyframesSent, 2);
	TestTrue(TEXT("The first send is for a unit nothing was sent for"),
	         Host.LastSendDecision.Reason == ERTSKeyframeSendReason::NoPredictionSent);
	TestNear(*this, TEXT("The prediction ends when the unit arrives"), Host.LastWirePrediction.GetEndTime(), 3.0,
	         Tolerance);
	TestTrue(TEXT("A tick that sends nothing builds no prediction"), Host.LastDecision.Prediction.GetIsEmpty());
	TestTrue(TEXT("The first prediction for a unit tells the client to start afresh"),
	         Host.LastWirePrediction.bIsTeleport);

	// Without a known path the prediction is a straight line of the prediction length, renewed when it runs out.
	constexpr int32 NumStraightTicks = 100;
	FTestHostSender StraightHost;
	for (int32 Tick = 0; Tick <= NumStraightTicks; ++Tick)
	{
		const bool bSent = StraightHost.Tick(MakeDrivingState(Tick * HostTickSeconds));
		const bool bIsRenewal = bSent && Tick > 0;
		if (bIsRenewal && StraightHost.LastSendDecision.Reason != ERTSKeyframeSendReason::PredictionRunningOut)
		{
			AddError(FString::Printf(TEXT("Tick %d: a straight run is only renewed because it runs out"), Tick));
		}
	}
	// Predictions of 4 s, renewed 0.3 s before their end: sent at 0 s, near 3.7 s and near 7.5 s.
	TestEqual(TEXT("Ten seconds straight on cost three sends"), StraightHost.NumSends, 3);
	TestEqual(TEXT("Each straight prediction is two keyframes"), StraightHost.NumKeyframesSent, 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendStoppedTest, "RTS.Net.Keyframes.SendDecision.StoppedSendsOnce",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendStoppedTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendDecisionTestsPrivate;
	constexpr int32 NumTicks = 100;
	FTestHostSender Host;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		Host.Tick(MakeUnitState(Tick * HostTickSeconds, Start, 45.f, FVector::ZeroVector));
	}
	TestEqual(TEXT("A unit that stands still costs one send"), Host.NumSends, 1);
	TestEqual(TEXT("A unit that stands still is one keyframe"), Host.NumKeyframesSent, 1);

	// A unit that stops while its prediction says it drives on: one keyframe to stop the client's unit.
	constexpr int32 StopTick = 10;
	FTestHostSender StoppingHost;
	const FVector StopPosition = MakeDrivingState(StopTick * HostTickSeconds).Position;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = Tick * HostTickSeconds;
		const FRTSUnitMoveState State = Tick < StopTick
			                                ? MakeDrivingState(Time)
			                                : MakeUnitState(Time, StopPosition, 0.f, FVector::ZeroVector);
		const bool bSent = StoppingHost.Tick(State);
		if (bSent != (Tick == 0 || Tick == StopTick))
		{
			AddError(FString::Printf(TEXT("Tick %d: only the start and the stop are sent"), Tick));
		}
		if (Tick == StopTick)
		{
			TestTrue(TEXT("The stop is sent because the prediction would drive on"),
			         StoppingHost.LastSendDecision.Reason == ERTSKeyframeSendReason::StoppedBeforePredictionEnd);
			TestEqual(TEXT("A stop is one keyframe"), StoppingHost.LastWirePrediction.NumKeyframes, 1);
		}
	}
	TestEqual(TEXT("Driving off and stopping cost two sends"), StoppingHost.NumSends, 2);
	const FRTSMoveSample Held = StoppingHost.Record.LastSent.Evaluate(NumTicks * HostTickSeconds);
	TestNearPosition(*this, TEXT("The client holds the unit where it stopped"), Held.Position, StopPosition, 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendDeviationTest, "RTS.Net.Keyframes.SendDecision.DeviationSendsCorrection",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendDeviationTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendDecisionTestsPrivate;
	constexpr double CheckTime = 1.0;
	FTestHostSender Host;
	Host.Tick(MakeDrivingState(0.0));

	// Pushed 15 cm aside: inside the tolerance of 20 cm.
	FRTSUnitMoveState Nudged = MakeDrivingState(CheckTime);
	Nudged.Position.Y += 15.0;
	TestFalse(TEXT("A unit inside the position tolerance sends nothing"), Host.Tick(Nudged));

	// Pushed 30 cm aside: a correction from now.
	FRTSUnitMoveState Pushed = MakeDrivingState(CheckTime);
	Pushed.Position.Y += 30.0;
	TestTrue(TEXT("A unit outside the position tolerance sends"), Host.Tick(Pushed));
	TestTrue(TEXT("The reason is the position"),
	         Host.LastSendDecision.Reason == ERTSKeyframeSendReason::PositionOutOfTolerance);
	TestNear(*this, TEXT("The decision reports how far off the client was"),
	         Host.LastSendDecision.PositionErrorCm, 30.0, 2.0);
	TestNear(*this, TEXT("The correction starts now"), Host.LastWirePrediction.Keyframes[0].TimeSeconds, CheckTime,
	         Tolerance);
	TestNearPosition(*this, TEXT("The correction starts where the unit is"),
	                 Host.LastWirePrediction.Keyframes[0].Position, Pushed.Position, 2.0);
	TestNear(*this, TEXT("The correction predicts a full prediction length ahead"),
	         Host.LastWirePrediction.GetEndTime(), CheckTime + Host.Settings.MaxPredictionSeconds, Tolerance);
	TestNearPosition(*this, TEXT("After the correction the client draws the unit where it is"),
	                 Host.Record.LastSent.Evaluate(CheckTime).Position, Pushed.Position, 2.0);
	TestNearPosition(*this, TEXT("Before the correction the client still draws the old line"),
	                 Host.Record.LastSent.Evaluate(0.0).Position, Start, 2.0);

	// It drives on along the corrected line: nothing more.
	FRTSUnitMoveState OnCorrectedLine = MakeDrivingState(CheckTime + HostTickSeconds);
	OnCorrectedLine.Position.Y += 30.0;
	TestFalse(TEXT("A unit that follows the correction sends nothing"), Host.Tick(OnCorrectedLine));

	// Turned 8 degrees while the prediction holds the yaw: above the tolerance of 3 degrees.
	FRTSUnitMoveState Turned = OnCorrectedLine;
	Turned.YawDegrees = 8.f;
	TestTrue(TEXT("A unit outside the yaw tolerance sends"), Host.Tick(Turned));
	TestTrue(TEXT("The reason is the yaw"),
	         Host.LastSendDecision.Reason == ERTSKeyframeSendReason::YawOutOfTolerance);
	TestNear(*this, TEXT("The decision reports how far the yaw was off"), Host.LastSendDecision.YawErrorDegrees,
	         8.0, 0.01);

	// A unit kind without a facing: the yaw check is off.
	FTestHostSender NoYawHost;
	NoYawHost.Settings.YawToleranceDegrees = 180.f;
	NoYawHost.Tick(MakeDrivingState(0.0));
	FRTSUnitMoveState TurnedAround = MakeDrivingState(CheckTime);
	TurnedAround.YawDegrees = 180.f;
	TestFalse(TEXT("With a yaw tolerance of 180 the yaw never sends"), NoYawHost.Tick(TurnedAround));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendPredictionShapeTest, "RTS.Net.Keyframes.SendDecision.PredictionShape",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendPredictionShapeTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendDecisionTestsPrivate;
	const FRTSKeyframeSendSettings Settings = FRTSKeyframeSendSettings();
	constexpr double Now = 50.0;

	// A path with a point on top of the unit, two corners close by and a point far beyond the prediction length.
	const TArray<FVector> Path = {
		Start, Start + FVector(300.0, 0.0, 0.0), Start + FVector(300.0, 600.0, 0.0),
		Start + FVector(3300.0, 600.0, 0.0)
	};
	FRTSUnitMoveState OnPath = MakeUnitState(Now, Start, 0.f, AlongX);
	OnPath.PathPointsAhead = TConstArrayView<FVector>(Path);
	OnPath.PathSpeedCmPerSecond = static_cast<float>(SpeedCmPerSecond);
	const FRTSMovePrediction PathPrediction = FRTSKeyframeSendRules::BuildPrediction(OnPath, Settings, false, 0.f);
	TestEqual(TEXT("Now, two corners and the cut-off: four keyframes"), PathPrediction.NumKeyframes, 4);
	TestNear(*this, TEXT("The first corner is reached after one second"), PathPrediction.Keyframes[1].TimeSeconds,
	         Now + 1.0, Tolerance);
	TestNearPosition(*this, TEXT("The second keyframe is the first corner"), PathPrediction.Keyframes[1].Position,
	                 Path[1], Tolerance);
	TestNear(*this, TEXT("The second corner is reached after three seconds"),
	         PathPrediction.Keyframes[2].TimeSeconds, Now + 3.0, Tolerance);
	TestNear(*this, TEXT("The prediction ends at the prediction length"), PathPrediction.GetEndTime(),
	         Now + Settings.MaxPredictionSeconds, Tolerance);
	TestNearPosition(*this, TEXT("The last keyframe lies on the way to the far point"),
	                 PathPrediction.Keyframes[3].Position, Start + FVector(600.0, 600.0, 0.0), Tolerance);
	// The unit faces along the leg it drives; with an unknown turn rate it turns evenly over the leg.
	TestNear(*this, TEXT("At the first corner the unit still faces along X"), PathPrediction.Keyframes[1].YawDegrees,
	         0.0, 0.01);
	TestNear(*this, TEXT("At the second corner the unit faces along the leg it drove"),
	         PathPrediction.Keyframes[2].YawDegrees, 90.0, 0.01);
	TestNear(*this, TEXT("At the cut-off a tenth of the turn into the third leg is done"),
	         PathPrediction.Keyframes[3].YawDegrees, 81.0, 0.01);

	// With a known turn rate the turn into a leg ends where it ends, with a keyframe of its own.
	const TArray<FVector> TwoLegs = {Start + FVector(300.0, 0.0, 0.0), Start + FVector(300.0, 600.0, 0.0)};
	FRTSUnitMoveState Steering = OnPath;
	Steering.PathPointsAhead = TConstArrayView<FVector>(TwoLegs);
	Steering.MaxTurnRateDegreesPerSecond = 90.f;
	const FRTSMovePrediction SteerPrediction = FRTSKeyframeSendRules::BuildPrediction(Steering, Settings, false, 0.f);
	TestEqual(TEXT("Now, the corner, the end of the turn and the end of the leg"), SteerPrediction.NumKeyframes, 4);
	TestNear(*this, TEXT("A turn of 90 degrees at 90 degrees per second ends a second into the leg"),
	         SteerPrediction.Keyframes[2].TimeSeconds, Now + 2.0, Tolerance);
	TestNearPosition(*this, TEXT("The turn ends on the leg"), SteerPrediction.Keyframes[2].Position,
	                 Start + FVector(300.0, 300.0, 0.0), Tolerance);
	TestNear(*this, TEXT("When the turn ends the unit faces along the leg"), SteerPrediction.Keyframes[2].YawDegrees,
	         90.0, 0.01);
	TestNear(*this, TEXT("The unit keeps facing along the leg to its end"), SteerPrediction.Keyframes[3].YawDegrees,
	         90.0, 0.01);

	// A unit that does not face along its path keeps the yaw the caller's turn rate gives.
	FRTSUnitMoveState Reversing = OnPath;
	Reversing.bYawFollowsPath = false;
	const FRTSMovePrediction ReversePrediction = FRTSKeyframeSendRules::BuildPrediction(Reversing, Settings, false,
	                                                                                  0.f);
	TestNear(*this, TEXT("A unit that does not face along its path keeps its yaw"),
	         ReversePrediction.Keyframes[2].YawDegrees, 0.0, 0.01);

	// More corners than a prediction holds: it ends at the last corner that fits.
	const TArray<FVector> ManyCorners = {
		Start + FVector(100.0, 0.0, 0.0), Start + FVector(100.0, 100.0, 0.0), Start + FVector(200.0, 100.0, 0.0),
		Start + FVector(200.0, 200.0, 0.0), Start + FVector(300.0, 200.0, 0.0)
	};
	OnPath.PathPointsAhead = TConstArrayView<FVector>(ManyCorners);
	const FRTSMovePrediction CappedPrediction = FRTSKeyframeSendRules::BuildPrediction(OnPath, Settings, false,
	                                                                                 0.f);
	TestEqual(TEXT("A prediction never holds more than its maximum"), CappedPrediction.NumKeyframes,
	          FRTSMovePrediction::MaxKeyframes);
	TestNearPosition(*this, TEXT("A capped prediction ends on a corner"),
	                 CappedPrediction.Keyframes[FRTSMovePrediction::MaxKeyframes - 1].Position, ManyCorners[2],
	                 Tolerance);

	// A unit that turns 90 degrees per second: the prediction stops before the turn passes 170 degrees.
	const FRTSUnitMoveState Turning = MakeUnitState(Now, Start, 10.f, AlongX);
	const FRTSMovePrediction TurnPrediction = FRTSKeyframeSendRules::BuildPrediction(Turning, Settings, false, 90.f);
	const double ExpectedTurnSeconds = FRTSKeyframeSendRules::MaxPredictedTurnDegrees / 90.0;
	TestEqual(TEXT("A turning unit without a path is two keyframes"), TurnPrediction.NumKeyframes, 2);
	TestNear(*this, TEXT("A fast turn shortens the prediction"), TurnPrediction.GetEndTime(),
	         Now + ExpectedTurnSeconds, Tolerance);
	TestNear(*this, TEXT("The predicted yaw is the yaw now plus the turn"), TurnPrediction.Keyframes[1].YawDegrees,
	         10.0 + FRTSKeyframeSendRules::MaxPredictedTurnDegrees, 0.01);

	// Turning on the spot counts as moving: the client must see the turn.
	const FRTSUnitMoveState Pivoting = MakeUnitState(Now, Start, 0.f, FVector::ZeroVector);
	const FRTSMovePrediction PivotPrediction = FRTSKeyframeSendRules::BuildPrediction(Pivoting, Settings, false,
	                                                                                20.f);
	TestEqual(TEXT("A unit that turns on the spot is two keyframes"), PivotPrediction.NumKeyframes, 2);
	TestNearPosition(*this, TEXT("A unit that turns on the spot stays in place"),
	                 PivotPrediction.Keyframes[1].Position, Start, Tolerance);
	TestNear(*this, TEXT("A unit that turns on the spot is predicted to turn on"),
	         PivotPrediction.Keyframes[1].YawDegrees, 20.0 * Settings.MaxPredictionSeconds, 0.01);

	const FRTSMovePrediction StillPrediction = FRTSKeyframeSendRules::BuildPrediction(
		MakeUnitState(Now, Start, 0.f, FVector::ZeroVector), Settings, true, 0.f);
	TestEqual(TEXT("A unit that stands still is one keyframe"), StillPrediction.NumKeyframes, 1);
	return true;
}

#endif
