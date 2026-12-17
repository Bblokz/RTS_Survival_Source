// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the keyframe pieces together, on the simulation in RTSKeyframeSimulationHarness.h: a known route, a
// route the host only knows the velocity of (with the true turn rate, and with only a transform), a range of
// speeds, and a line that delays and loses a prediction. Lines that lose and delay more are in
// RTSKeyframeSimulationLossTests.cpp.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeSimulationHarness.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSKeyframeSimulationTestsPrivate
{
	/** The numbers one run without a known route may not pass. */
	struct FVelocityOnlyBounds
	{
		double MaxErrorCm = 0.0;
		double MaxPopCm = 0.0;
		double MaxYawErrorDegrees = 0.0;
		int32 MaxKeyframes = 0;
	};

	void TestVelocityOnlyRun(FAutomationTestBase& Test, const RTSKeyframeSimulationHarness::FSimResult& Result,
	                         const FVelocityOnlyBounds& Bounds)
	{
		using namespace RTSKeyframeTestHelpers;
		RTSKeyframeSimulationHarness::TestRunWasMeasured(Test, Result, RTSKeyframeSimulationHarness::SimulatedSeconds);
		TestAtMost(Test, TEXT("Without a known route the drawn unit stays near the real one"), Result.MaxErrorCm,
		           Bounds.MaxErrorCm);
		TestAtMost(Test, TEXT("Without a known route a correction does not make the drawn unit jump"), Result.MaxPopCm,
		           Bounds.MaxPopCm);
		TestAtMost(Test, TEXT("Without a known route the drawn unit faces nearly like the real one"),
		           Result.MaxYawErrorDegrees, Bounds.MaxYawErrorDegrees);
		TestAtMost(Test, TEXT("A minute without a known route still costs few keyframes"), Result.NumKeyframes,
		           Bounds.MaxKeyframes);
		Test.TestEqual(TEXT("The client never ran out of prediction while the unit drove"), Result.NumHeldFrames, 0);
		Test.TestEqual(TEXT("On a line that loses nothing, nothing is sent twice"), Result.NumResends, 0);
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

	TestRunWasMeasured(*this, Result, SimulatedSeconds);
	TestEqual(TEXT("On a line that loses nothing, nothing is sent twice"), Result.NumResends, 0);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationVelocityYawRateGivenTest,
                                 "RTS.Net.Keyframes.Simulation.VelocityOnlyYawRateGiven",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationVelocityYawRateGivenTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationTestsPrivate;
	// The host knows the unit's velocity and its true turn rate, not its route. Every corner is a surprise: the
	// host corrects on the next tick and the client bends towards the correction from what it draws.
	// Bounds: 1.5 times the measured 14.99 cm, 5.76 cm and 4.53 degrees, and 47 keyframes plus a fifth.
	FVelocityOnlyBounds Bounds;
	Bounds.MaxErrorCm = 22.5;
	Bounds.MaxPopCm = 8.7;
	Bounds.MaxYawErrorDegrees = 6.8;
	Bounds.MaxKeyframes = 56;

	FKeyframeSimulation Simulation;
	Simulation.bHostKnowsPath = false;
	const FSimResult Result = Simulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_VELOCITY_YAW_RATE_GIVEN"), Result);
	TestVelocityOnlyRun(*this, Result, Bounds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationVelocityYawRateMeasuredTest,
                                 "RTS.Net.Keyframes.Simulation.VelocityOnlyYawRateMeasured",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationVelocityYawRateMeasuredTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationTestsPrivate;
	// The host knows only what a transform gives: position, yaw and velocity. The turn rate is measured by the
	// rules, which costs a correction more per corner: the first one of a turn predicts no turn yet.
	// Bounds: 1.5 times the measured 14.99 cm, 5.76 cm and 4.53 degrees, and 69 keyframes plus a fifth.
	FVelocityOnlyBounds Bounds;
	Bounds.MaxErrorCm = 22.5;
	Bounds.MaxPopCm = 8.7;
	Bounds.MaxYawErrorDegrees = 6.8;
	Bounds.MaxKeyframes = 83;

	FKeyframeSimulation Simulation;
	Simulation.bHostKnowsPath = false;
	Simulation.bHostKnowsYawRate = false;
	const FSimResult Result = Simulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_VELOCITY_YAW_RATE_MEASURED"), Result);
	TestVelocityOnlyRun(*this, Result, Bounds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationSpeedSweepTest,
                                 "RTS.Net.Keyframes.Simulation.VelocityOnlySpeedSweep",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationSpeedSweepTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationTestsPrivate;
	// How the corners fall on the host ticks changes with the speed; one lucky speed proves nothing. The host
	// knows the velocity only and measures the turn rate itself.
	constexpr double SlowestSpeedCmPerSecond = 300.0;
	constexpr double SpeedStepCmPerSecond = 100.0;
	constexpr int32 NumSpeeds = 6;
	// Per speed 1.5 times the measured error (9.98, 13.07, 10.32, 19.93, 28.23, 27.47 cm) and one-frame slide
	// (1.39, 2.77, 2.72, 3.18, 4.11, 3.90 cm), and the measured keyframes (70, 75, 63, 63, 59, 59) plus a fifth.
	constexpr double MaxAllowedErrorCm[NumSpeeds] = {15.0, 19.6, 15.5, 29.9, 42.3, 41.2};
	constexpr double MaxAllowedPopCm[NumSpeeds] = {2.1, 4.2, 4.1, 4.8, 6.2, 5.9};
	constexpr int32 MaxAllowedKeyframes[NumSpeeds] = {84, 90, 76, 76, 71, 71};
	constexpr double MaxAllowedYawErrorDegrees = 7.7;
	for (int32 SpeedIndex = 0; SpeedIndex < NumSpeeds; ++SpeedIndex)
	{
		const double Speed = SlowestSpeedCmPerSecond + SpeedIndex * SpeedStepCmPerSecond;
		FKeyframeSimulation Simulation;
		Simulation.bHostKnowsPath = false;
		Simulation.bHostKnowsYawRate = false;
		Simulation.Route.SpeedCmPerSecond = Speed;
		const FSimResult Result = Simulation.Run();
		LogResult(*FString::Printf(TEXT("RTS_NET_KEYFRAME_SIM_SPEED_SWEEP speed_cm_per_s=%d"),
		                           FMath::RoundToInt32(Speed)), Result);
		FVelocityOnlyBounds Bounds;
		Bounds.MaxErrorCm = MaxAllowedErrorCm[SpeedIndex];
		Bounds.MaxPopCm = MaxAllowedPopCm[SpeedIndex];
		Bounds.MaxYawErrorDegrees = MaxAllowedYawErrorDegrees;
		Bounds.MaxKeyframes = MaxAllowedKeyframes[SpeedIndex];
		TestVelocityOnlyRun(*this, Result, Bounds);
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
	// line for seconds (about 15 m off). With it the cost is the corner seen 0.4 s late: measured 81.22 cm off
	// and a slide of 11.93 cm in one frame. Bounds are 1.5 times that.
	constexpr double MaxAllowedSpikeErrorCm = 122.0;
	constexpr double MaxAllowedSpikePopCm = 18.0;
	constexpr int32 MaxAllowedSpikeHeldFrames = 5;
	FKeyframeSimulation SpikeSimulation;
	SpikeSimulation.bHostKnowsPath = false;
	SpikeSimulation.Route.TurnRateDegreesPerSecond = FastTurnRateDegreesPerSecond;
	SpikeSimulation.DelayedMessageNumber = SpikedMessageNumber;
	SpikeSimulation.MessageDelaySeconds = SpikeSeconds;
	const FSimResult SpikeResult = SpikeSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_SPIKE"), SpikeResult);
	TestRunWasMeasured(*this, SpikeResult, SimulatedSeconds);
	TestEqual(TEXT("The prediction that arrived after newer ones was ignored"), SpikeResult.NumStalePredictions, 1);
	TestAtMost(*this, TEXT("A late prediction costs a late corner, not a unit on the old line"),
	           SpikeResult.MaxErrorCm, MaxAllowedSpikeErrorCm);
	TestAtMost(*this, TEXT("A late prediction does not make the drawn unit jump"), SpikeResult.MaxPopCm,
	           MaxAllowedSpikePopCm);
	TestAtMost(*this, TEXT("A late prediction does not leave the client without prediction"),
	           SpikeResult.NumHeldFrames, MaxAllowedSpikeHeldFrames);

	// The same spike and a prediction that never arrives. The client does not report it, so the host sends the
	// unit's state again after the resend wait: the client is never off by more than the spike already cost.
	// Without the reports it measures 1091 cm off, 2.88 s to recover and a slide of 180 cm.
	constexpr double MaxAllowedRecoverySeconds = 0.5;
	FKeyframeSimulation LossSimulation;
	LossSimulation.bHostKnowsPath = false;
	LossSimulation.Route.TurnRateDegreesPerSecond = FastTurnRateDegreesPerSecond;
	LossSimulation.DelayedMessageNumber = SpikedMessageNumber;
	LossSimulation.MessageDelaySeconds = SpikeSeconds;
	LossSimulation.LostMessageNumber = LostMessage;
	const FSimResult LossResult = LossSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_SPIKE_AND_LOSS"), LossResult);
	TestRunWasMeasured(*this, LossResult, SimulatedSeconds);
	TestEqual(TEXT("With a loss on top the late prediction is still ignored"), LossResult.NumStalePredictions, 1);
	TestTrue(TEXT("The lost prediction was sent again"), LossResult.NumResends >= 1);
	TestAtMost(*this, TEXT("A lost prediction costs no more error than the spike did"), LossResult.MaxErrorCm,
	           MaxAllowedSpikeErrorCm);
	TestAtMost(*this, TEXT("A lost prediction does not make the drawn unit jump"), LossResult.MaxPopCm,
	           MaxAllowedSpikePopCm);
	TestAtMost(*this, TEXT("After a lost prediction the client does not run out of prediction"),
	           LossResult.NumHeldFrames, MaxAllowedSpikeHeldFrames);
	TestAtMost(*this, TEXT("After a lost prediction the client is right again within the resend wait"),
	           LossResult.RecoverySeconds, MaxAllowedRecoverySeconds);
	return true;
}

#endif
