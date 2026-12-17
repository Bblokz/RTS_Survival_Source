// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the keyframe pieces together on lines that lose, delay and jitter, and on a curved route, on the
// simulation in RTSKeyframeSimulationHarness.h. Every bound is about 1.5 times what the run measures.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeSimulationHarness.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSKeyframeSimulationLossTestsPrivate
{
	constexpr double StandingRunSeconds = 10.0;
	// The error left by the rounding of the wire.
	constexpr double MaxWireErrorCm = 2.5;

	/** The worst of a set of runs that each lose one thing. */
	struct FWorstOfRuns
	{
		double MaxErrorCm = 0.0;
		double MaxPopCm = 0.0;
		double RecoverySeconds = 0.0;
		int32 NumHeldFrames = 0;
		// Runs that ended with the drawn unit away from the real one.
		int32 NumNeverRecovered = 0;
		int32 MostExtraMessages = 0;
		int32 NumDroppedNeeded = 0;

		void Add(const RTSKeyframeSimulationHarness::FSimResult& Result, const int32 NumMessagesWithoutLoss)
		{
			MaxErrorCm = FMath::Max(MaxErrorCm, Result.MaxErrorCm);
			MaxPopCm = FMath::Max(MaxPopCm, Result.MaxPopCm);
			RecoverySeconds = FMath::Max(RecoverySeconds, Result.RecoverySeconds);
			NumHeldFrames = FMath::Max(NumHeldFrames, Result.NumHeldFrames);
			NumNeverRecovered += Result.FinalErrorCm > RTSKeyframeSimulationHarness::RecoveredWithinCm ? 1 : 0;
			MostExtraMessages = FMath::Max(MostExtraMessages, Result.NumMessages - NumMessagesWithoutLoss);
			NumDroppedNeeded += Result.NumDroppedNeeded;
		}
	};

	RTSKeyframeSimulationHarness::FKeyframeSimulation MakeSimulation(const bool bHostKnowsPath, const bool bClientAcks)
	{
		RTSKeyframeSimulationHarness::FKeyframeSimulation Simulation;
		Simulation.bHostKnowsPath = bHostKnowsPath;
		// Without a route the host gets a transform only and measures the turn rate itself.
		Simulation.bHostKnowsYawRate = bHostKnowsPath;
		Simulation.bClientAcks = bClientAcks;
		return Simulation;
	}

	/** Runs the minute once per message, with that message lost. */
	FWorstOfRuns RunEachMessageLost(const bool bHostKnowsPath, const bool bClientAcks, int32& OutNumMessages)
	{
		OutNumMessages = MakeSimulation(bHostKnowsPath, bClientAcks).Run().NumMessages;
		FWorstOfRuns Worst;
		for (int32 LostMessage = 1; LostMessage <= OutNumMessages; ++LostMessage)
		{
			RTSKeyframeSimulationHarness::FKeyframeSimulation Simulation = MakeSimulation(bHostKnowsPath, bClientAcks);
			Simulation.LostMessageNumber = LostMessage;
			Worst.Add(Simulation.Run(), OutNumMessages);
		}
		return Worst;
	}

	void LogWorst(const TCHAR* Tag, const FWorstOfRuns& Worst, const int32 NumMessages)
	{
		UE_LOG(LogTemp, Display,
		       TEXT("%s messages_without_loss=%d worst_error_cm=%.2f worst_pop_cm=%.2f worst_recovery_s=%.2f worst_held_frames=%d never_recovered=%d most_extra_messages=%d"),
		       Tag, NumMessages, Worst.MaxErrorCm, Worst.MaxPopCm, Worst.RecoverySeconds, Worst.NumHeldFrames,
		       Worst.NumNeverRecovered, Worst.MostExtraMessages);
	}

	/** A unit that stands at one spot for ten seconds; the host has no route for it. */
	RTSKeyframeSimulationHarness::FKeyframeSimulation MakeStandingSimulation()
	{
		RTSKeyframeSimulationHarness::FKeyframeSimulation Simulation = MakeSimulation(false, true);
		Simulation.Route.SetPoints({FVector(1013.0, 977.0, 31.0), FVector(1113.0, 977.0, 31.0)});
		Simulation.Route.SpeedCmPerSecond = 0.0;
		Simulation.SecondsToRun = StandingRunSeconds;
		return Simulation;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationEachLostTest,
                                 "RTS.Net.Keyframes.Simulation.EachMessageLostInTurn",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationEachLostTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationLossTestsPrivate;
	// The reports travel back with the delay and jitter of the line; a lost prediction is sent again when its
	// report stays away for the resend wait. Without the reports the worst loss on the known route measures
	// 1493 cm off, a slide of 249 cm and 11.45 s to recover, and losing the last message is never repaired.
	constexpr double MaxRecoverySeconds = 0.5;
	constexpr int32 MaxHeldFrames = 9;
	constexpr int32 MaxExtraMessages = 3;
	// Known route: measured 43.0 cm, slide 7.3 cm, 0.35 s, 2 messages more.
	constexpr double MaxKnownErrorCm = 65.0;
	constexpr double MaxKnownPopCm = 11.0;
	int32 NumKnownMessages = 0;
	const FWorstOfRuns Known = RunEachMessageLost(true, true, NumKnownMessages);
	LogWorst(TEXT("RTS_NET_KEYFRAME_SIM_EACH_LOST_KNOWN"), Known, NumKnownMessages);
	TestTrue(TEXT("The known route sends messages to lose"), NumKnownMessages > 5);
	TestAtMost(*this, TEXT("Known route: whichever prediction is lost, the drawn unit stays near the real one"),
	           Known.MaxErrorCm, MaxKnownErrorCm);
	TestAtMost(*this, TEXT("Known route: the repair of a lost prediction does not make the drawn unit jump"),
	           Known.MaxPopCm, MaxKnownPopCm);
	TestAtMost(*this, TEXT("Known route: a lost prediction is repaired within the resend wait"), Known.RecoverySeconds,
	           MaxRecoverySeconds);
	TestAtMost(*this, TEXT("Known route: the client hardly runs out of prediction"), Known.NumHeldFrames, MaxHeldFrames);
	TestEqual(TEXT("Known route: no loss leaves the unit in the wrong place"), Known.NumNeverRecovered, 0);
	TestAtMost(*this, TEXT("Known route: a loss costs a few messages"), Known.MostExtraMessages, MaxExtraMessages);
	TestEqual(TEXT("Known route: no keyframe that was drawn from got lost"), Known.NumDroppedNeeded, 0);

	// Velocity only, turn rate measured: measured 101.4 cm, slide 16.7 cm, 0.35 s, 1 message more. Without the
	// reports: 1376 cm, 222 cm, 9.45 s and one loss never repaired.
	constexpr double MaxVelocityErrorCm = 152.0;
	constexpr double MaxVelocityPopCm = 25.0;
	int32 NumVelocityMessages = 0;
	const FWorstOfRuns Velocity = RunEachMessageLost(false, true, NumVelocityMessages);
	LogWorst(TEXT("RTS_NET_KEYFRAME_SIM_EACH_LOST_VELOCITY_ONLY"), Velocity, NumVelocityMessages);
	TestAtMost(*this, TEXT("Velocity only: whichever prediction is lost, the drawn unit stays near the real one"),
	           Velocity.MaxErrorCm, MaxVelocityErrorCm);
	TestAtMost(*this, TEXT("Velocity only: the repair of a lost prediction does not make the drawn unit jump"),
	           Velocity.MaxPopCm, MaxVelocityPopCm);
	TestAtMost(*this, TEXT("Velocity only: a lost prediction is repaired within the resend wait"),
	           Velocity.RecoverySeconds, MaxRecoverySeconds);
	TestAtMost(*this, TEXT("Velocity only: the client hardly runs out of prediction"), Velocity.NumHeldFrames,
	           MaxHeldFrames);
	TestEqual(TEXT("Velocity only: no loss leaves the unit in the wrong place"), Velocity.NumNeverRecovered, 0);
	TestAtMost(*this, TEXT("Velocity only: a loss costs a few messages"), Velocity.MostExtraMessages, MaxExtraMessages);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationOnlyKeyframeLostTest,
                                 "RTS.Net.Keyframes.Simulation.OnlyKeyframeOrStopLost",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationOnlyKeyframeLostTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationLossTestsPrivate;
	// A unit that stands still is one keyframe for as long as it stands. Lost, the client would never draw it.
	constexpr int32 MinDrawnFrames = 500;
	FKeyframeSimulation StandingSimulation = MakeStandingSimulation();
	StandingSimulation.LostMessageNumber = 1;
	const FSimResult Standing = StandingSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_STANDING_KEYFRAME_LOST"), Standing);
	TestEqual(TEXT("The lost keyframe of a standing unit is sent once more"), Standing.NumMessages, 2);
	TestEqual(TEXT("The second one is a resend"), Standing.NumResends, 1);
	TestTrue(TEXT("The client draws the standing unit for nearly the whole run"),
	         Standing.NumMeasuredFrames >= MinDrawnFrames);
	TestAtMost(*this, TEXT("The client draws the standing unit where it stands"), Standing.MaxErrorCm, MaxWireErrorCm);

	// The last message of a drive is the keyframe that stops the client's unit at the goal. Lost, the client
	// drives on along the last line: 1101 cm past the goal, for good. Measured with reports: 101.4 cm for 0.28 s.
	constexpr double MaxOvershootCm = 152.0;
	constexpr double MaxRecoverySeconds = 0.45;
	const int32 NumMessages = MakeSimulation(false, true).Run().NumMessages;
	FKeyframeSimulation StopSimulation = MakeSimulation(false, true);
	StopSimulation.LostMessageNumber = NumMessages;
	const FSimResult Stop = StopSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_STOP_KEYFRAME_LOST"), Stop);
	TestEqual(TEXT("The lost stop is sent once more"), Stop.NumMessages, NumMessages + 1);
	TestAtMost(*this, TEXT("A lost stop lets the client's unit overshoot for a moment only"), Stop.MaxErrorCm,
	           MaxOvershootCm);
	TestAtMost(*this, TEXT("A lost stop is repaired within the resend wait"), Stop.RecoverySeconds, MaxRecoverySeconds);
	TestAtMost(*this, TEXT("After a lost stop the client's unit ends at the goal"), Stop.FinalErrorCm, MaxWireErrorCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationAckLostTest, "RTS.Net.Keyframes.Simulation.AckLost",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationAckLostTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationLossTestsPrivate;
	// A lost report costs a resend the client did not need, nothing else: measured 1 or 2 messages more.
	constexpr int32 MaxExtraMessages = 3;
	constexpr double MaxPopCm = 1.0;
	const int32 NumMessages = MakeSimulation(true, true).Run().NumMessages;
	int32 MostExtraMessages = 0;
	double WorstErrorCm = 0.0;
	double WorstPopCm = 0.0;
	for (int32 LostAck = 1; LostAck <= NumMessages; ++LostAck)
	{
		FKeyframeSimulation Simulation = MakeSimulation(true, true);
		Simulation.FirstLostAckNumber = LostAck;
		Simulation.LastLostAckNumber = LostAck;
		const FSimResult Result = Simulation.Run();
		MostExtraMessages = FMath::Max(MostExtraMessages, Result.NumMessages - NumMessages);
		WorstErrorCm = FMath::Max(WorstErrorCm, Result.MaxErrorCm);
		WorstPopCm = FMath::Max(WorstPopCm, Result.MaxPopCm);
	}
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_NET_KEYFRAME_SIM_ACK_LOST messages_without_loss=%d most_extra_messages=%d worst_error_cm=%.2f pop_cm=%.2f"),
	       NumMessages, MostExtraMessages, WorstErrorCm, WorstPopCm);
	TestTrue(TEXT("A lost report is noticed: the prediction goes out again"), MostExtraMessages >= 1);
	TestAtMost(*this, TEXT("A lost report costs a few messages"), MostExtraMessages, MaxExtraMessages);
	TestAtMost(*this, TEXT("A resend the client did not need does not move the drawn unit off"), WorstErrorCm,
	           MaxWireErrorCm);
	TestAtMost(*this, TEXT("A resend the client did not need does not make the drawn unit jump"), WorstPopCm, MaxPopCm);

	// No report ever arrives: the wait doubles up to two seconds, so ten seconds of a standing unit cost eight
	// messages, not one per tick.
	constexpr int32 MaxMessagesWithoutAnyAck = 9;
	constexpr int32 ManyAcks = 1000;
	FKeyframeSimulation DeafSimulation = MakeStandingSimulation();
	DeafSimulation.FirstLostAckNumber = 1;
	DeafSimulation.LastLostAckNumber = ManyAcks;
	const FSimResult Deaf = DeafSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_NO_ACK_ARRIVES"), Deaf);
	TestTrue(TEXT("Without any report the host keeps trying"), Deaf.NumResends >= 3);
	TestAtMost(*this, TEXT("Without any report the resends thin out"), Deaf.NumMessages, MaxMessagesWithoutAnyAck);
	TestAtMost(*this, TEXT("Resends of a standing unit leave it where it stands"), Deaf.MaxErrorCm, MaxWireErrorCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationLateLineTest, "RTS.Net.Keyframes.Simulation.JitterUniform100",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationLateLineTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationLossTestsPrivate;
	// Travel times spread evenly over 50 to 150 ms while the client draws 100 ms behind: about every third
	// correction arrives after the moment it starts at. Jumped to, the worst is a slide of 34.47 cm in one frame;
	// blended in it measures 7.27 cm. The error (53.07 cm) is the lateness itself and stays.
	constexpr double WideJitterSeconds = 0.1;
	constexpr double MaxAllowedPopCm = 11.0;
	constexpr double MaxAllowedErrorCm = 80.0;
	FKeyframeSimulation JitterSimulation = MakeSimulation(false, true);
	JitterSimulation.Jitter = WideJitterSeconds;
	const FSimResult JitterResult = JitterSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_JITTER_100"), JitterResult);
	TestRunWasMeasured(*this, JitterResult, SimulatedSeconds);
	TestAtMost(*this, TEXT("With 100 ms of jitter a late correction does not make the drawn unit jump"),
	           JitterResult.MaxPopCm, MaxAllowedPopCm);
	TestAtMost(*this, TEXT("With 100 ms of jitter the drawn unit is off by the lateness, not more"),
	           JitterResult.MaxErrorCm, MaxAllowedErrorCm);

	// On a known route late predictions agree with what is drawn: nothing to blend, nothing to cut (0.97 cm).
	constexpr double MaxAllowedKnownPopCm = 1.5;
	FKeyframeSimulation KnownSimulation = MakeSimulation(true, true);
	KnownSimulation.Jitter = WideJitterSeconds;
	const FSimResult KnownResult = KnownSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_JITTER_100_KNOWN"), KnownResult);
	TestAtMost(*this, TEXT("With 100 ms of jitter a known route is still drawn on the real one"),
	           KnownResult.MaxErrorCm, MaxWireErrorCm);
	TestAtMost(*this, TEXT("With 100 ms of jitter a known route is drawn without jumps"), KnownResult.MaxPopCm,
	           MaxAllowedKnownPopCm);

	// The travel time rises from 50 to 150 ms at 20 s while a unit drives 7 m/s: until the clock has followed,
	// every correction is late. Measured from 19 s on: jumped to, a slide of 82.84 cm; blended in, 12.31 cm.
	constexpr double FastSpeedCmPerSecond = 700.0;
	constexpr double RiseAtSeconds = 20.0;
	constexpr double MeasureFromSeconds = 19.0;
	constexpr double TravelAfterRiseSeconds = 0.15;
	constexpr double MaxAllowedRisePopCm = 18.5;
	constexpr double MaxAllowedRiseErrorCm = 129.0;
	FKeyframeSimulation RiseSimulation = MakeSimulation(false, true);
	RiseSimulation.bHostKnowsYawRate = true;
	RiseSimulation.Route.SpeedCmPerSecond = FastSpeedCmPerSecond;
	RiseSimulation.LaterBaseTravel = TravelAfterRiseSeconds;
	RiseSimulation.LaterTravelFromTime = RiseAtSeconds;
	RiseSimulation.MeasureFromTime = MeasureFromSeconds;
	const FSimResult RiseResult = RiseSimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_LATENCY_RISE"), RiseResult);
	TestAtMost(*this, TEXT("When the travel time rises a late correction does not make the drawn unit jump"),
	           RiseResult.MaxPopCm, MaxAllowedRisePopCm);
	TestAtMost(*this, TEXT("When the travel time rises the drawn unit is off by the lateness, not more"),
	           RiseResult.MaxErrorCm, MaxAllowedRiseErrorCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSimulationCurvedRouteTest, "RTS.Net.Keyframes.Simulation.CurvedRoute",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSimulationCurvedRouteTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSimulationHarness;
	using namespace RTSKeyframeSimulationLossTestsPrivate;
	// Forty seconds over straights and arcs of 10, 5, 8 and 3 m radius, handed out as a point every 25 cm. The
	// unit faces along the segment it is on. A prediction holds four keyframes, so an arc is a few chords within
	// the position tolerance and a new prediction about every second on it. Measured: 41 messages, 154
	// keyframes, 19.74 cm, a slide of 0.51 cm, 4.70 degrees, at most 15 keyframes held.
	constexpr double PointSpacingCm = 25.0;
	constexpr double CurvedRunSeconds = 40.0;
	constexpr int32 MaxAllowedMessages = 50;
	constexpr int32 MaxAllowedKeyframes = 190;
	constexpr double MaxAllowedErrorCm = 25.0;
	constexpr double MaxAllowedPopCm = 0.8;
	constexpr double MaxAllowedYawErrorDegrees = 7.0;
	FKeyframeSimulation Simulation = MakeSimulation(true, true);
	Simulation.Route.SetPoints(MakeCurvedRoutePoints(PointSpacingCm));
	Simulation.Route.TurnRateDegreesPerSecond = 0.f;
	Simulation.SecondsToRun = CurvedRunSeconds;
	const FSimResult Result = Simulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_CURVED_ROUTE"), Result);
	TestRunWasMeasured(*this, Result, CurvedRunSeconds);
	TestAtMost(*this, TEXT("A curved route costs about a message per second of arc"), Result.NumMessages,
	           MaxAllowedMessages);
	TestAtMost(*this, TEXT("A curved route costs few keyframes"), Result.NumKeyframes, MaxAllowedKeyframes);
	TestAtMost(*this, TEXT("On a curved route the drawn unit stays within the position tolerance"), Result.MaxErrorCm,
	           MaxAllowedErrorCm);
	TestAtMost(*this, TEXT("On a curved route the drawn unit does not jump"), Result.MaxPopCm, MaxAllowedPopCm);
	TestAtMost(*this, TEXT("On a curved route the drawn unit faces along the curve"), Result.MaxYawErrorDegrees,
	           MaxAllowedYawErrorDegrees);
	TestEqual(TEXT("On a curved route the client never ran out of prediction"), Result.NumHeldFrames, 0);
	TestEqual(TEXT("On a curved route nothing is sent twice"), Result.NumResends, 0);
	TestAtMost(*this, TEXT("The client's timeline holds the keyframes of a curved route"), Result.MaxKeyframesHeld,
	           FRTSMoveTimeline::Capacity);

	// The same route with a transform only: measured 47 messages, 93 keyframes, 20.34 cm, a slide of 3.11 cm.
	constexpr int32 MaxAllowedVelocityKeyframes = 115;
	constexpr double MaxAllowedVelocityErrorCm = 30.0;
	constexpr double MaxAllowedVelocityPopCm = 4.7;
	FKeyframeSimulation VelocitySimulation = MakeSimulation(false, true);
	VelocitySimulation.Route.SetPoints(MakeCurvedRoutePoints(PointSpacingCm));
	VelocitySimulation.Route.TurnRateDegreesPerSecond = 0.f;
	VelocitySimulation.SecondsToRun = CurvedRunSeconds;
	const FSimResult VelocityResult = VelocitySimulation.Run();
	LogResult(TEXT("RTS_NET_KEYFRAME_SIM_CURVED_ROUTE_VELOCITY_ONLY"), VelocityResult);
	TestRunWasMeasured(*this, VelocityResult, CurvedRunSeconds);
	TestAtMost(*this, TEXT("A curved route without a known path still costs few keyframes"),
	           VelocityResult.NumKeyframes, MaxAllowedVelocityKeyframes);
	TestAtMost(*this, TEXT("A curved route without a known path is drawn near the real unit"),
	           VelocityResult.MaxErrorCm, MaxAllowedVelocityErrorCm);
	TestAtMost(*this, TEXT("A curved route without a known path is drawn without jumps"), VelocityResult.MaxPopCm,
	           MaxAllowedVelocityPopCm);
	return true;
}

#endif
