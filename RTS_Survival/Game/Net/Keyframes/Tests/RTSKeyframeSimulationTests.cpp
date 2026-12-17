// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the keyframe pieces together, on the simulation in RTSKeyframeSimulationHarness.h: a known route, a
// route the host only knows the velocity of, a range of speeds, and a line that delays and loses a prediction.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeSimulationHarness.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSKeyframeSimulationTestsPrivate
{
	// The client's clock needs its first packet: the first frames have nothing to measure.
	constexpr int32 MinMeasuredFrames = 3500;
	// The client draws 0.1 s behind, so for the first 0.1 s it shows the unit at its first position.
	constexpr int32 MaxBeforeFirstFrames = 8;
	constexpr double SquareRootOfTwo = 1.41421356;

	/** What every run must show whatever the route knowledge: the client drew the unit and lost no keyframe. */
	void TestRunWasMeasured(FAutomationTestBase& Test, const RTSKeyframeSimulationHarness::FSimResult& Result)
	{
		Test.TestTrue(TEXT("The client drew the unit for nearly the whole run"),
		              Result.NumMeasuredFrames >= MinMeasuredFrames);
		Test.TestTrue(TEXT("Something was sent"), Result.NumKeyframes > 0);
		RTSKeyframeTestHelpers::TestAtMost(Test, TEXT("Only the first frames are drawn before the first keyframe"),
		                                   Result.NumBeforeFirstFrames, MaxBeforeFirstFrames);
		Test.TestEqual(TEXT("The client never lost a keyframe it was drawing from"), Result.NumDroppedNeeded, 0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationKnownPathTest, "RTS.Net.Keyframes.Simulation.KnownPath",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationKnownPathTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationTestsPrivate;
	// The route and the turn rate are known, so the only error left is the rounding of the wire: under 2 cm.
	constexpr double MaxAllowedErrorCm = 2.5;
	constexpr double MaxAllowedPopCm = 1.0;
	constexpr double MaxAllowedYawErrorDegrees = 1.0;
	// 600 host ticks. A prediction per corner or per 3.7 s, three keyframes each when it holds a turn.
	constexpr int32 MaxAllowedKeyframes = 45;

	FKeyframeSimulation Simulation;
	const FSimResult Result = Simulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM"), Result);

	TestRunWasMeasured(*this, Result);
	TestAtMost(*this, TEXT("With a known route the drawn unit stays on the real one"), Result.MaxErrorCm,
	           MaxAllowedErrorCm);
	TestAtMost(*this, TEXT("With a known route the drawn unit never jumps"), Result.MaxPopCm, MaxAllowedPopCm);
	TestAtMost(*this, TEXT("With a known route and turn rate the drawn unit faces like the real one"),
	           Result.MaxYawErrorDegrees, MaxAllowedYawErrorDegrees);
	TestAtMost(*this, TEXT("A minute on a known route costs few keyframes"), Result.NumKeyframes,
	           MaxAllowedKeyframes);
	TestEqual(TEXT("The client never ran out of prediction while the unit drove"), Result.NumHeldFrames, 0);
	TestEqual(TEXT("On a steady line no prediction arrives late"), Result.NumStalePredictions, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationVelocityOnlyTest, "RTS.Net.Keyframes.Simulation.VelocityOnly",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationVelocityOnlyTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationTestsPrivate;
	// Every corner is a surprise. The host corrects on the next tick; the client bends towards the correction
	// from what it draws, so it is off by less than the position tolerance plus a part of one tick of travel.
	constexpr double MaxAllowedErrorCm = 30.0;
	constexpr double MaxAllowedPopCm = 15.0;
	// The yaw tolerance plus what the unit turns before the correction is drawn.
	constexpr double MaxAllowedYawErrorDegrees = 10.0;
	constexpr int32 MaxAllowedKeyframes = 60;

	FKeyframeSimulation Simulation;
	Simulation.bHostKnowsPath = false;
	const FSimResult Result = Simulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_VELOCITY_ONLY"), Result);

	TestRunWasMeasured(*this, Result);
	TestAtMost(*this, TEXT("Without a known route the drawn unit stays near the real one"), Result.MaxErrorCm,
	           MaxAllowedErrorCm);
	TestAtMost(*this, TEXT("Without a known route a correction does not make the drawn unit jump"), Result.MaxPopCm,
	           MaxAllowedPopCm);
	TestAtMost(*this, TEXT("Without a known route the drawn unit faces nearly like the real one"),
	           Result.MaxYawErrorDegrees, MaxAllowedYawErrorDegrees);
	TestAtMost(*this, TEXT("A minute without a known route still costs few keyframes"), Result.NumKeyframes,
	           MaxAllowedKeyframes);
	TestEqual(TEXT("The client never ran out of prediction while the unit drove"), Result.NumHeldFrames, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationSpeedSweepTest,
                                 "RTS.Net.Keyframes.Simulation.VelocityOnlySpeedSweep",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationSpeedSweepTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationTestsPrivate;
	// How the corners fall on the host ticks changes with the speed; one lucky speed proves nothing.
	constexpr double SlowestSpeedCmPerSecond = 300.0;
	constexpr double SpeedStepCmPerSecond = 100.0;
	constexpr int32 NumSpeeds = 6;
	// A correction is drawn from where the unit is drawn, so no frame moves the unit much further than it drove.
	constexpr double MaxAllowedPopCm = 15.0;
	for (int32 SpeedIndex = 0; SpeedIndex < NumSpeeds; ++SpeedIndex)
	{
		const double Speed = SlowestSpeedCmPerSecond + SpeedIndex * SpeedStepCmPerSecond;
		FKeyframeSimulation Simulation;
		Simulation.bHostKnowsPath = false;
		Simulation.Route.SpeedCmPerSecond = Speed;
		const FSimResult Result = Simulation.Run();
		LogResult(*FString::Printf(TEXT("RTS_NET_KEYFRAME_SIM_SPEED_SWEEP speed_cm_per_s=%d"),
		                           FMath::RoundToInt32(Speed)), Result);

		// A corner between two ticks: the unit is at most one tick of travel along each of the two legs away from
		// where a straight line would have it, on top of the tolerance.
		const double MaxAllowedErrorCm = Simulation.Host.Settings.PositionToleranceCm
			+ Speed * HostTickSeconds * SquareRootOfTwo;
		TestRunWasMeasured(*this, Result);
		TestAtMost(*this, *FString::Printf(TEXT("At %.0f cm/s the drawn unit stays near the real one"), Speed),
		           Result.MaxErrorCm, MaxAllowedErrorCm);
		TestAtMost(*this, *FString::Printf(TEXT("At %.0f cm/s a correction does not make the drawn unit jump"), Speed),
		           Result.MaxPopCm, MaxAllowedPopCm);
		TestEqual(*FString::Printf(TEXT("At %.0f cm/s the client never ran out of prediction"), Speed),
		          Result.NumHeldFrames, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationSpikeAndLossTest,
                                 "RTS.Net.Keyframes.Simulation.JitterSpikeAndLoss",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationSpikeAndLossTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationTestsPrivate;
	// The host only knows the velocity and the unit turns fast, so a corner is several predictions in a row:
	// the third prediction of the run is the first one of the first corner, and the next ones follow within
	// 0.2 s. Held up for 0.4 s it arrives after them.
	constexpr float FastTurnRateDegreesPerSecond = 360.f;
	constexpr int32 SpikedMessageNumber = 3;
	constexpr double SpikeSeconds = 0.4;
	// A prediction between two corners: the one the client drives the long leg on.
	constexpr int32 LostMessage = 9;

	// Without the sequence rule the late prediction would wipe the newer ones and send the unit down the old
	// line for seconds (about 15 m off). With it the cost is the corner seen 0.4 s late.
	constexpr double MaxAllowedSpikeErrorCm = 150.0;
	constexpr int32 MaxAllowedSpikeHeldFrames = 5;
	FKeyframeSimulation SpikeSimulation;
	SpikeSimulation.bHostKnowsPath = false;
	SpikeSimulation.Route.TurnRateDegreesPerSecond = FastTurnRateDegreesPerSecond;
	SpikeSimulation.DelayedMessageNumber = SpikedMessageNumber;
	SpikeSimulation.MessageDelaySeconds = SpikeSeconds;
	const FSimResult SpikeResult = SpikeSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_SPIKE"), SpikeResult);
	TestRunWasMeasured(*this, SpikeResult);
	TestEqual(TEXT("The prediction that arrived after newer ones was ignored"), SpikeResult.NumStalePredictions, 1);
	TestAtMost(*this, TEXT("A late prediction costs a late corner, not a unit on the old line"),
	           SpikeResult.MaxErrorCm, MaxAllowedSpikeErrorCm);
	TestAtMost(*this, TEXT("A late prediction does not leave the client without prediction"),
	           SpikeResult.NumHeldFrames, MaxAllowedSpikeHeldFrames);

	// The same spike and a prediction that never arrives. The host believes the client has it and sends nothing
	// until its own rules trigger again, so the client is wrong until then: at most one prediction length.
	const int32 MaxAllowedLossHeldFrames = FMath::RoundToInt32(
		SpikeSimulation.Host.Settings.MaxPredictionSeconds * ClientFramesPerSecond);
	const double MaxAllowedRecoverySeconds = SpikeSimulation.Host.Settings.MaxPredictionSeconds;
	FKeyframeSimulation LossSimulation;
	LossSimulation.bHostKnowsPath = false;
	LossSimulation.Route.TurnRateDegreesPerSecond = FastTurnRateDegreesPerSecond;
	LossSimulation.DelayedMessageNumber = SpikedMessageNumber;
	LossSimulation.MessageDelaySeconds = SpikeSeconds;
	LossSimulation.LostMessageNumber = LostMessage;
	const FSimResult LossResult = LossSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_SPIKE_AND_LOSS"), LossResult);
	TestRunWasMeasured(*this, LossResult);
	TestEqual(TEXT("With a loss on top the late prediction is still ignored"), LossResult.NumStalePredictions, 1);
	TestAtMost(*this, TEXT("After a lost prediction the client holds the unit for at most one prediction length"),
	           LossResult.NumHeldFrames, MaxAllowedLossHeldFrames);
	TestAtMost(*this, TEXT("After a lost prediction the client is right again within one prediction length"),
	           LossResult.RecoverySeconds, MaxAllowedRecoverySeconds);
	TestTrue(TEXT("The lost prediction was noticed by the measurement"), LossResult.RecoverySeconds > 0.0);
	return true;
}

#endif
