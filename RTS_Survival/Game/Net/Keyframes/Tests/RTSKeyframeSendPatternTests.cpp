// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSKeyframeSendRules over twenty seconds of one movement pattern each: how many predictions a unit costs
// when its path is dense, it lies outside the wire box, it creeps, jitters, pivots, accelerates or holds bad data.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSKeyframeSendPatternTestsPrivate
{
	constexpr double HostTickSeconds = 0.1;
	constexpr double PatternSeconds = 20.0;
	constexpr int32 NumTicks = 200;
	const FVector Start(1000.0, 2000.0, 0.0);

	double GetTickTime(const int32 Tick)
	{
		return Tick * HostTickSeconds;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendDensePathTest,
                                 "RTS.Net.Keyframes.SendDecision.DensePathDoesNotSendEveryTick",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendDensePathTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendPatternTestsPrivate;
	// A straight path given as a point every 25 cm, 200 points ahead, the way a path follower hands it out.
	constexpr double SpeedCmPerSecond = 437.0;
	constexpr double PointSpacingCm = 25.0;
	constexpr int32 NumPointsAhead = 200;
	// A prediction of 4 s every 3.7 s is 6 sends; the stretches of 64 points make each 3 keyframes.
	constexpr int32 MaxAllowedSends = 8;
	constexpr int32 MaxAllowedKeyframes = 24;
	const FVector Velocity(SpeedCmPerSecond, 0.0, 0.0);
	FTestHostSender Host;
	TArray<FVector> PointsAhead;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		const double Travelled = SpeedCmPerSecond * Time;
		const int32 NextPoint = FMath::FloorToInt32(Travelled / PointSpacingCm) + 1;
		PointsAhead.Reset();
		for (int32 Point = NextPoint; Point < NextPoint + NumPointsAhead; ++Point)
		{
			PointsAhead.Add(Start + FVector(PointSpacingCm * Point, 0.0, 0.0));
		}
		FRTSUnitMoveState State = MakeUnitStateWithYawRate(Time, Start + FVector(Travelled, 0.0, 0.0), 0.f, Velocity,
		                                                   0.f);
		State.PathPointsAhead = TConstArrayView<FVector>(PointsAhead);
		State.PathSpeedCmPerSecond = static_cast<float>(SpeedCmPerSecond);
		Host.Tick(State);
	}
	TestTrue(TEXT("Something was sent"), Host.NumSends > 0);
	TestAtMost(*this, TEXT("A dense straight path costs a send per prediction length, not per tick"), Host.NumSends,
	           MaxAllowedSends);
	TestAtMost(*this, TEXT("Points on one line do not each become a keyframe"), Host.NumKeyframesSent,
	           MaxAllowedKeyframes);
	TestTrue(TEXT("Every prediction of the dense path reaches well ahead"),
	         Host.LastWirePrediction.GetEndTime() - Host.LastWirePrediction.Keyframes[0].TimeSeconds > 3.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendOutsideBoxTest,
                                 "RTS.Net.Keyframes.SendDecision.OutsideBoxDoesNotSendEveryTick",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendOutsideBoxTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendPatternTestsPrivate;
	// A unit standing 50 cm past the edge of the wire box: the client can only be told the edge.
	constexpr double BoxEdgeX = 100000.0;
	constexpr double OutsideByCm = 50.0;
	FTestHostSender StandingHost;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		StandingHost.Tick(MakeUnitStateWithYawRate(GetTickTime(Tick), FVector(BoxEdgeX + OutsideByCm, 0.0, 0.0), 0.f,
		                                           FVector::ZeroVector, 0.f));
	}
	TestEqual(TEXT("A unit standing outside the wire box is sent once"), StandingHost.NumSends, 1);
	TestTrue(TEXT("The decision says the unit is outside the wire box"), StandingHost.LastDecision.bIsOutsideWireBox);
	TestNear(*this, TEXT("The client holds the unit on the edge of the box"),
	         StandingHost.Record.LastSent.Evaluate(PatternSeconds).Position.X, BoxEdgeX, 2.0);

	// An aircraft 10 m above the top of the box, flying straight: sends like any unit flying straight.
	constexpr double AircraftHeightCm = 26000.0;
	constexpr double AircraftSpeedCmPerSecond = 3000.0;
	constexpr int32 MaxAllowedAircraftSends = 8;
	const FVector AircraftVelocity(AircraftSpeedCmPerSecond, 0.0, 0.0);
	FTestHostSender AircraftHost;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		AircraftHost.Tick(MakeUnitStateWithYawRate(Time, FVector(AircraftSpeedCmPerSecond * Time, 0.0, AircraftHeightCm),
		                                           0.f, AircraftVelocity, 0.f));
	}
	TestAtMost(*this, TEXT("An aircraft above the wire box costs a send per prediction length, not per tick"),
	           AircraftHost.NumSends, MaxAllowedAircraftSends);
	TestTrue(TEXT("The decision says the aircraft is outside the wire box"),
	         AircraftHost.LastDecision.bIsOutsideWireBox);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendStopHysteresisTest,
                                 "RTS.Net.Keyframes.SendDecision.StopThresholdHysteresis",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendStopHysteresisTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendPatternTestsPrivate;
	// A unit that creeps at 5 cm/s while its reported speed flips between 4 and 6 around the stopped limit of 5.
	constexpr double CreepCmPerSecond = 5.0;
	constexpr double SpeedBelowLimit = 4.0;
	constexpr double SpeedAboveLimit = 6.0;
	// The start, the stop, and a new standing position each time the creep adds up to the standing tolerance.
	constexpr int32 MaxAllowedSends = 6;
	FTestHostSender Host;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		const double ReportedSpeed = (Tick % 2 == 1) ? SpeedBelowLimit : SpeedAboveLimit;
		Host.Tick(MakeUnitStateWithYawRate(Time, Start + FVector(CreepCmPerSecond * Time, 0.0, 0.0), 0.f,
		                                   FVector(ReportedSpeed, 0.0, 0.0), 0.f));
	}
	TestAtMost(*this, TEXT("A speed that flips around the stopped limit does not send every tick"), Host.NumSends,
	           MaxAllowedSends);
	TestTrue(TEXT("The creeping unit ends up counted as standing"), Host.Record.bIsStopped);

	// The two limits, one decision at a time.
	const FRTSKeyframeSendSettings Settings = FRTSKeyframeSendSettings();
	const FRTSWirePositionGrid NoBox = FRTSWirePositionGrid();
	constexpr double SpeedBetweenLimits = 8.0;
	constexpr double SpeedAboveMovingLimit = 12.0;
	const FRTSUnitMoveState Between = MakeUnitStateWithYawRate(1.0, Start, 0.f, FVector(SpeedBetweenLimits, 0.0, 0.0),
	                                                           0.f);
	const FRTSUnitMoveState Fast = MakeUnitStateWithYawRate(1.0, Start, 0.f, FVector(SpeedAboveMovingLimit, 0.0, 0.0),
	                                                        0.f);
	FRTSMoveSendRecord MovingRecord;
	TestFalse(TEXT("A moving unit between the limits still counts as moving"),
	          FRTSKeyframeSendRules::Decide(MovingRecord, Between, Settings, NoBox).bIsStopped);
	FRTSMoveSendRecord StoppedRecord;
	StoppedRecord.bIsStopped = true;
	TestTrue(TEXT("A standing unit between the limits still counts as standing"),
	         FRTSKeyframeSendRules::Decide(StoppedRecord, Between, Settings, NoBox).bIsStopped);
	TestFalse(TEXT("A standing unit above the moving limit counts as moving"),
	          FRTSKeyframeSendRules::Decide(StoppedRecord, Fast, Settings, NoBox).bIsStopped);
	TestTrue(TEXT("Decide leaves the record alone"), StoppedRecord.bIsStopped && StoppedRecord.LastSent.GetIsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendNonFiniteTest, "RTS.Net.Keyframes.SendDecision.NonFiniteStateIsRefused",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendNonFiniteTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendPatternTestsPrivate;
	// From 1 s on the unit's position is not a number (a physics blow-up).
	constexpr int32 FirstBrokenTick = 10;
	const double NotANumber = std::numeric_limits<double>::quiet_NaN();
	const FVector GoodPosition(5.0, 0.0, 0.0);
	FTestHostSender Host;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const FVector Position = Tick < FirstBrokenTick ? GoodPosition : FVector(NotANumber, 0.0, 0.0);
		const bool bSent = Host.Tick(MakeUnitStateWithYawRate(GetTickTime(Tick), Position, 0.f, FVector::ZeroVector,
		                                                      0.f));
		const bool bWasRefused = Host.LastDecision.Reason == ERTSKeyframeSendReason::RefusedStateNotFinite;
		if (Tick >= FirstBrokenTick && (bSent || not bWasRefused))
		{
			AddError(FString::Printf(TEXT("Tick %d: a state that is not finite is refused with its own reason"), Tick));
		}
	}
	TestEqual(TEXT("Only the good state was sent"), Host.NumSends, 1);
	TestEqual(TEXT("Every broken tick was refused"), Host.NumRefused, NumTicks - FirstBrokenTick + 1);
	TestTrue(TEXT("A refused decision is no reason to send"), not Host.LastDecision.GetShouldSend());
	TestNearPosition(*this, TEXT("The client keeps the last good position"),
	                 Host.Record.LastSent.Evaluate(PatternSeconds).Position, GoodPosition, 2.0);

	// Each field on its own.
	const FRTSKeyframeSendSettings Settings = FRTSKeyframeSendSettings();
	const FRTSMoveSendRecord Record = FRTSMoveSendRecord();
	const float FloatNotANumber = std::numeric_limits<float>::quiet_NaN();
	const FRTSUnitMoveState BadTime = MakeUnitState(std::numeric_limits<double>::infinity(), Start, 0.f, FVector::ZeroVector);
	const FRTSUnitMoveState BadYaw = MakeUnitState(1.0, Start, FloatNotANumber, FVector::ZeroVector);
	const FRTSUnitMoveState BadVelocity = MakeUnitState(1.0, Start, 0.f, FVector(0.0, NotANumber, 0.0));
	const FRTSUnitMoveState BadYawRate = MakeUnitStateWithYawRate(1.0, Start, 0.f, FVector::ZeroVector, FloatNotANumber);
	for (const FRTSUnitMoveState* State : {&BadTime, &BadYaw, &BadVelocity, &BadYawRate})
	{
		TestTrue(TEXT("A field that is not finite refuses the state"),
		         FRTSKeyframeSendRules::Decide(Record, *State, Settings, Host.Grid).Reason
		         == ERTSKeyframeSendReason::RefusedStateNotFinite);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendAcceleratingTest, "RTS.Net.Keyframes.SendDecision.Accelerating",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendAcceleratingTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendPatternTestsPrivate;
	// Two seconds of speeding up at 300 cm/s2, two seconds of braking at the same rate, over and over. A
	// prediction is a straight line at the speed of the moment, so it is off by the tolerance after
	// sqrt(2 * 20 / 300) = 0.37 s: about 2.8 sends per second. This is the measured cost of predicting without
	// an acceleration term; the bound keeps it from getting worse unnoticed.
	constexpr double AccelerationCmPerSecondSquared = 300.0;
	constexpr double PhaseSeconds = 2.0;
	constexpr double MaxSendsPerSecond = 3.0;
	const double DistancePerCycle = AccelerationCmPerSecondSquared * PhaseSeconds * PhaseSeconds;
	FTestHostSender Host;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		const double Cycles = FMath::FloorToDouble(Time / (2.0 * PhaseSeconds));
		const double InCycle = Time - Cycles * 2.0 * PhaseSeconds;
		const bool bSpeedsUp = InCycle < PhaseSeconds;
		const double TimeToStandstill = 2.0 * PhaseSeconds - InCycle;
		const double Speed = AccelerationCmPerSecondSquared * (bSpeedsUp ? InCycle : TimeToStandstill);
		const double InCycleDistance = bSpeedsUp
			                               ? 0.5 * AccelerationCmPerSecondSquared * InCycle * InCycle
			                               : DistancePerCycle
			                               - 0.5 * AccelerationCmPerSecondSquared * TimeToStandstill * TimeToStandstill;
		const FVector Position = Start + FVector(Cycles * DistancePerCycle + InCycleDistance, 0.0, 0.0);
		Host.Tick(MakeUnitStateWithYawRate(Time, Position, 0.f, FVector(Speed, 0.0, 0.0), 0.f));
	}
	const double SendsPerSecond = Host.NumSends / PatternSeconds;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_KEYFRAME_SEND_ACCELERATING sends=%d keyframes=%d sends_per_s=%.2f"),
	       Host.NumSends, Host.NumKeyframesSent, SendsPerSecond);
	TestAtMost(*this, TEXT("A unit that speeds up and brakes stays below the send bound"), SendsPerSecond,
	           MaxSendsPerSecond);
	TestTrue(TEXT("A unit that speeds up and brakes does send corrections"), Host.NumSends > 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendStandingNoiseTest,
                                 "RTS.Net.Keyframes.SendDecision.StandingNoiseSendsNothing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendStandingNoiseTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendPatternTestsPrivate;
	// A unit that stands still while its position jitters up to 15 cm on each axis (a hull settling on physics):
	// never further than the position tolerance of 20 cm from its spot only when measured from the middle, and
	// up to 42 cm from one sample to another.
	constexpr double NoiseCm = 15.0;
	constexpr double NoiseRateX = 40.0;
	constexpr double NoiseRateY = 31.0;
	FTestHostSender Host;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		const FVector Noise(NoiseCm * FMath::Sin(NoiseRateX * Time), NoiseCm * FMath::Cos(NoiseRateY * Time), 0.0);
		Host.Tick(MakeUnitStateWithYawRate(Time, Start + Noise, 0.f, FVector::ZeroVector, 0.f));
	}
	TestEqual(TEXT("Jitter below the tolerance around a standing unit sends nothing after the first keyframe"),
	          Host.NumSends, 1);

	// A real move of a standing unit beyond the standing tolerance is still sent.
	const FVector Moved = Start + FVector(60.0, 0.0, 0.0);
	TestTrue(TEXT("A standing unit that is pushed further than the standing tolerance is sent"),
	         Host.Tick(MakeUnitStateWithYawRate(PatternSeconds + HostTickSeconds, Moved, 0.f, FVector::ZeroVector, 0.f)));
	TestTrue(TEXT("The reason is the position"),
	         Host.LastSendDecision.Reason == ERTSKeyframeSendReason::PositionOutOfTolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendPivotTest, "RTS.Net.Keyframes.SendDecision.PivotInPlace",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendPivotTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendPatternTestsPrivate;
	// A tank turning on the spot at 60 degrees per second whose caller gives no turn rate.
	constexpr float TurnRate = 60.f;
	// A prediction may turn 170 degrees: 2.8 s each. With the first two sends that is 9 in twenty seconds.
	constexpr int32 MaxAllowedSends = 12;
	constexpr int32 CheckTick = 2;
	constexpr double MeasuredRateTolerance = 1.0;
	FTestHostSender Host;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		Host.Tick(MakeUnitState(Time, Start, TurnRate * static_cast<float>(Time), FVector::ZeroVector));
		if (Tick == CheckTick)
		{
			TestNear(*this, TEXT("The turn rate is measured from what was sent"),
			         Host.LastDecision.YawRateDegreesPerSecond, TurnRate, MeasuredRateTolerance);
			TestFalse(TEXT("A unit that turns on the spot counts as moving"), Host.LastDecision.bIsStopped);
		}
	}
	TestAtMost(*this, TEXT("A pivot without a given turn rate costs a send per predicted arc, not per tick"),
	           Host.NumSends, MaxAllowedSends);
	TestTrue(TEXT("The pivot was predicted: sends carry a keyframe ahead"),
	         Host.NumKeyframesSent > Host.NumSends);

	// It stops turning after five seconds: one more send to stop the client's turn, then nothing.
	constexpr int32 StopTick = 50;
	constexpr int32 MaxAllowedSendsWithStop = 6;
	FTestHostSender StoppingHost;
	int32 NumSendsAfterStop = 0;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double TurnedSeconds = GetTickTime(FMath::Min(Tick, StopTick));
		const bool bSent = StoppingHost.Tick(MakeUnitState(GetTickTime(Tick), Start,
		                                                   TurnRate * static_cast<float>(TurnedSeconds),
		                                                   FVector::ZeroVector));
		NumSendsAfterStop += (bSent && Tick > StopTick + 10) ? 1 : 0;
	}
	TestAtMost(*this, TEXT("A pivot that ends costs few sends"), StoppingHost.NumSends, MaxAllowedSendsWithStop);
	TestEqual(TEXT("A second after the pivot ended nothing more is sent"), NumSendsAfterStop, 0);
	TestNear(*this, TEXT("The client holds the yaw the pivot ended on"),
	         FRotator3f::NormalizeAxis(StoppingHost.Record.LastSent.Evaluate(PatternSeconds).YawDegrees
		         - TurnRate * static_cast<float>(GetTickTime(StopTick))), 0.0, 1.0);
	return true;
}

#endif
