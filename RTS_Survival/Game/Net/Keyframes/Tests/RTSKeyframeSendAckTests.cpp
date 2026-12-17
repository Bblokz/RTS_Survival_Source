// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSKeyframeSendRules where the receiver's reports, the record's epoch, a measured turn rate or the
// wire box decide what goes out.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSKeyframeSendAckTestsPrivate
{
	constexpr double HostTickSeconds = 0.1;
	constexpr double Tolerance = 0.001;
	constexpr double SpeedCmPerSecond = 300.0;
	const FVector Start(1000.0, 2000.0, 0.0);
	const FVector AlongX(SpeedCmPerSecond, 0.0, 0.0);

	double GetTickTime(const int32 Tick)
	{
		return Tick * HostTickSeconds;
	}

	FRTSUnitMoveState MakeStandingState(const int32 Tick)
	{
		return RTSKeyframeTestHelpers::MakeUnitStateWithYawRate(GetTickTime(Tick), Start, 0.f, FVector::ZeroVector, 0.f);
	}

	FRTSUnitMoveState MakeDrivingState(const int32 Tick)
	{
		const double Time = GetTickTime(Tick);
		return RTSKeyframeTestHelpers::MakeUnitState(Time, Start + AlongX * Time, 0.f, AlongX);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendResendTest, "RTS.Net.Keyframes.SendDecision.UnackedIsResent",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendResendTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendAckTestsPrivate;
	constexpr int32 NumTicks = 100;
	// A standing unit whose receiver never reports: the keyframe goes out again after 0.25 s, then after twice
	// as long each time up to two seconds. Ten seconds: sends at 0, 0.3, 0.8, 1.8, 3.8, 5.8, 7.8 and 9.8 s.
	constexpr int32 MinSendsWithoutReport = 7;
	constexpr int32 MaxSendsWithoutReport = 9;
	FTestHostSender DeafHost;
	DeafHost.bAutoAck = false;
	double PreviousSendTime = 0.0;
	double PreviousGap = 0.0;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		if (not DeafHost.Tick(MakeStandingState(Tick)) || Tick == 0)
		{
			continue;
		}
		const double Gap = GetTickTime(Tick) - PreviousSendTime;
		if (DeafHost.LastSendDecision.Reason != ERTSKeyframeSendReason::ResendUnacked || Gap < PreviousGap - Tolerance)
		{
			AddError(FString::Printf(TEXT("Tick %d: an unreported keyframe is resent, each time after a longer wait"),
			                         Tick));
		}
		TestFalse(TEXT("A resend does not tell the client to start afresh"), DeafHost.LastWirePrediction.bIsTeleport);
		PreviousSendTime = GetTickTime(Tick);
		PreviousGap = Gap;
	}
	TestTrue(TEXT("Without a report the keyframe is sent again and again"), DeafHost.NumSends >= MinSendsWithoutReport);
	TestAtMost(*this, TEXT("Without a report the resends thin out"), DeafHost.NumSends, MaxSendsWithoutReport);
	TestAtMost(*this, TEXT("The wait between resends stops growing at its limit"), PreviousGap,
	           FRTSKeyframeSendRules::MaxResendWaitSeconds + HostTickSeconds + Tolerance);
	TestEqual(TEXT("Every send after the first is counted as a resend"), DeafHost.NumResends, DeafHost.NumSends - 1);

	// The report arrives: nothing more is sent.
	FTestHostSender HeardHost;
	HeardHost.bAutoAck = false;
	HeardHost.Tick(MakeStandingState(0));
	TestTrue(TEXT("A sent prediction waits for its report"), HeardHost.Record.bHasUnackedPrediction);
	TestTrue(TEXT("The report of the prediction sent is taken"),
	         FRTSKeyframeSendRules::NoteAck(HeardHost.Record, HeardHost.LastWirePrediction.Epoch,
	                                        HeardHost.LastWirePrediction.Sequence, HostTickSeconds));
	TestFalse(TEXT("After its report nothing waits"), HeardHost.Record.bHasUnackedPrediction);
	for (int32 Tick = 1; Tick <= NumTicks; ++Tick)
	{
		HeardHost.Tick(MakeStandingState(Tick));
	}
	TestEqual(TEXT("A reported keyframe is not sent again"), HeardHost.NumSends, 1);

	// With the resend wait at zero nothing is resent: the setting for a caller that has no reports yet.
	FTestHostSender NoResendHost;
	NoResendHost.bAutoAck = false;
	NoResendHost.Settings.ResendAfterSeconds = 0.0;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		NoResendHost.Tick(MakeStandingState(Tick));
	}
	TestEqual(TEXT("With the resend wait at zero nothing is resent"), NoResendHost.NumSends, 1);

	// A resend is the unit's state now, not the old prediction again.
	constexpr int32 ResendTick = 3;
	FTestHostSender DrivingHost;
	DrivingHost.bAutoAck = false;
	for (int32 Tick = 0; Tick <= ResendTick; ++Tick)
	{
		DrivingHost.Tick(MakeDrivingState(Tick));
	}
	TestEqual(TEXT("A driving unit without a report is sent a second time"), DrivingHost.NumSends, 2);
	TestTrue(TEXT("The reason is the missing report"),
	         DrivingHost.LastSendDecision.Reason == ERTSKeyframeSendReason::ResendUnacked);
	TestNear(*this, TEXT("The resend starts now"), DrivingHost.LastWirePrediction.Keyframes[0].TimeSeconds,
	         GetTickTime(ResendTick), Tolerance);
	TestNearPosition(*this, TEXT("The resend starts where the unit is now"),
	                 DrivingHost.LastWirePrediction.Keyframes[0].Position,
	                 MakeDrivingState(ResendTick).Position, 2.0);
	TestEqual(TEXT("The resend is a whole prediction"), DrivingHost.LastWirePrediction.NumKeyframes, 2);
	TestEqual(TEXT("The resend has the next sequence number"),
	          static_cast<int32>(DrivingHost.LastWirePrediction.Sequence), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendNoteAckTest, "RTS.Net.Keyframes.SendDecision.NoteAck",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendNoteAckTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendAckTestsPrivate;
	constexpr double SlowReportSeconds = 0.45;
	constexpr int32 PushTick = 10;
	constexpr int32 LastQuietTick = 16;
	constexpr int32 LastTick = 18;
	const FVector Pushed = Start + FVector(60.0, 0.0, 0.0);
	FTestHostSender Host;
	Host.bAutoAck = false;
	FRTSMoveSendRecord Untouched;
	TestFalse(TEXT("A report for a record that sent nothing is not taken"),
	          FRTSKeyframeSendRules::NoteAck(Untouched, 0, 0, 0.0));
	Host.Tick(MakeStandingState(0));
	TestFalse(TEXT("A report of another epoch is not taken"),
	          FRTSKeyframeSendRules::NoteAck(Host.Record, 1, 0, SlowReportSeconds));
	TestFalse(TEXT("A report of a prediction that was not sent yet is not taken"),
	          FRTSKeyframeSendRules::NoteAck(Host.Record, 0, 5, SlowReportSeconds));
	TestTrue(TEXT("Neither changed the record"), Host.Record.bHasUnackedPrediction);
	TestTrue(TEXT("The report of the prediction sent is taken"),
	         FRTSKeyframeSendRules::NoteAck(Host.Record, 0, 0, SlowReportSeconds));
	TestNear(*this, TEXT("The time to the report is the measured round trip"), Host.Record.RoundTripSeconds,
	         SlowReportSeconds, Tolerance);
	TestFalse(TEXT("The same report twice is not taken the second time"),
	          FRTSKeyframeSendRules::NoteAck(Host.Record, 0, 0, SlowReportSeconds));

	// On a line that slow the wait is 1.5 round trips (0.675 s), not the 0.25 s of the setting: a correction sent
	// at 1.0 s is not resent before its report can be back.
	for (int32 Tick = 5; Tick <= LastTick; ++Tick)
	{
		const FVector Position = Tick < PushTick ? Start : Pushed;
		const bool bSent = Host.Tick(MakeUnitStateWithYawRate(GetTickTime(Tick), Position, 0.f, FVector::ZeroVector, 0.f));
		const bool bMaySend = Tick == PushTick || Tick > LastQuietTick;
		if (bSent && not bMaySend)
		{
			AddError(FString::Printf(TEXT("Tick %d: resent before the report could be back"), Tick));
		}
	}
	TestEqual(TEXT("The push and one resend after the longer wait"), Host.NumSends, 3);
	TestTrue(TEXT("The last send is the resend"),
	         Host.LastSendDecision.Reason == ERTSKeyframeSendReason::ResendUnacked);

	// Two predictions out, the report names the first: the wait now counts from the second.
	FTestHostSender TwoOut;
	TwoOut.bAutoAck = false;
	TwoOut.Tick(MakeStandingState(0));
	TwoOut.Tick(MakeUnitStateWithYawRate(HostTickSeconds, Pushed, 0.f, FVector::ZeroVector, 0.f));
	TestEqual(TEXT("Two predictions went out"), TwoOut.NumSends, 2);
	TestTrue(TEXT("A report of the one before the last is taken"),
	         FRTSKeyframeSendRules::NoteAck(TwoOut.Record, 0, 0, HostTickSeconds + 0.05));
	TestTrue(TEXT("The last one still waits for its report"), TwoOut.Record.bHasUnackedPrediction);
	TestNear(*this, TEXT("The wait counts from the last one"), TwoOut.Record.OldestUnackedSendTimeSeconds,
	         HostTickSeconds, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendRecordEpochTest, "RTS.Net.Keyframes.SendDecision.RecordEpoch",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendRecordEpochTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendAckTestsPrivate;
	FTestHostSender Host;
	Host.Tick(MakeDrivingState(0));
	Host.Tick(MakeDrivingState(1));
	TestEqual(TEXT("A new record stamps epoch 0"), static_cast<int32>(Host.LastWirePrediction.Epoch), 0);

	// The unit left the receiver's vision and came back: Reset.
	Host.Record.Reset();
	TestEqual(TEXT("Reset starts the next epoch"), static_cast<int32>(Host.Record.Epoch), 1);
	TestEqual(TEXT("Reset keeps the sequence numbers going"), static_cast<int32>(Host.Record.NextSequence), 1);
	TestTrue(TEXT("Reset forgets what was sent"), Host.Record.LastSent.GetIsEmpty());
	TestTrue(TEXT("After Reset the unit is sent again"), Host.Tick(MakeDrivingState(2)));
	TestEqual(TEXT("The first prediction after Reset carries the new epoch"),
	          static_cast<int32>(Host.LastWirePrediction.Epoch), 1);
	TestTrue(TEXT("The first prediction after Reset tells the client to start afresh"),
	         Host.LastWirePrediction.bIsTeleport);

	// A teleport starts a new epoch as well: a prediction from before the jump that arrives after it is ignored
	// by the client, and so is the jump's own loss, because the next prediction carries the new epoch too.
	Host.bAutoAck = false;
	FRTSUnitMoveState Jumped = MakeDrivingState(3);
	Jumped.Position = FVector(5000.0, 5000.0, 0.0);
	Jumped.bIsTeleport = true;
	TestTrue(TEXT("A teleport is sent"), Host.Tick(Jumped));
	TestEqual(TEXT("A teleport starts the next epoch"), static_cast<int32>(Host.LastWirePrediction.Epoch), 2);
	TestFalse(TEXT("A report of the epoch before the teleport is not taken"),
	          FRTSKeyframeSendRules::NoteAck(Host.Record, 1, Host.LastWirePrediction.Sequence, GetTickTime(4)));
	TestTrue(TEXT("A report of the teleport's epoch is taken"),
	         FRTSKeyframeSendRules::NoteAck(Host.Record, 2, Host.LastWirePrediction.Sequence, GetTickTime(4)));

	// The client's side of it: a timeline that held the old stay takes the new epoch over as a fresh start.
	FRTSMoveTimeline Client;
	FRTSMovePrediction OldStay;
	OldStay.Sequence = 40000;
	OldStay.AddKeyframe(MakeKeyframe(0.0, Start, 0.f));
	Client.ApplyPrediction(OldStay, 0.0);
	TestTrue(TEXT("The client takes the teleport's prediction over whatever number it held"),
	         Client.ApplyPrediction(Host.LastWirePrediction, GetTickTime(3)) == ERTSPredictionApplyResult::Applied);
	TestEqual(TEXT("The client reports the epoch it holds"), static_cast<int32>(Client.GetLastEpoch()), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendMeasuredYawRateTest,
                                 "RTS.Net.Keyframes.SendDecision.MeasuredYawRate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendMeasuredYawRateTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendAckTestsPrivate;
	constexpr int32 NumTicks = 200;
	// A standing unit whose yaw jitters (a hull settling, a turret base) and whose caller gives no turn rate. The
	// jitter stays inside the yaw tolerance; a rate measured from it (up to 20 degrees per second) must not make
	// the unit count as turning. Committed without the rule: 5, 15 and 34 sends.
	constexpr int32 NumNoiseLevels = 3;
	constexpr float NoiseDegrees[NumNoiseLevels] = {0.2f, 0.5f, 1.f};
	constexpr double NoiseRate = 40.0;
	for (int32 Level = 0; Level < NumNoiseLevels; ++Level)
	{
		FTestHostSender SineHost;
		FTestHostSender FlipHost;
		for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
		{
			const double Time = GetTickTime(Tick);
			const float SineYaw = NoiseDegrees[Level] * static_cast<float>(FMath::Sin(NoiseRate * Time));
			const float FlipYaw = (Tick % 2 == 1) ? NoiseDegrees[Level] : -NoiseDegrees[Level];
			SineHost.Tick(MakeUnitState(Time, Start, SineYaw, FVector::ZeroVector));
			FlipHost.Tick(MakeUnitState(Time, Start, FlipYaw, FVector::ZeroVector));
		}
		TestEqual(*FString::Printf(TEXT("Yaw noise of %.1f degrees on a standing unit sends nothing more"),
		                           NoiseDegrees[Level]), SineHost.NumSends, 1);
		TestEqual(*FString::Printf(TEXT("A yaw that flips by %.1f degrees every tick sends nothing more"),
		                           NoiseDegrees[Level]), FlipHost.NumSends, 1);
	}

	// A yaw that snaps 90 degrees in one tick (a unit set to face a target): one keyframe with the new yaw. The
	// 900 degrees per second measured across the snap is one measurement, not a turn: no spin is predicted.
	constexpr int32 SnapTick = 10;
	constexpr int32 NumSnapTicks = 50;
	FTestHostSender SnapHost;
	for (int32 Tick = 0; Tick <= NumSnapTicks; ++Tick)
	{
		const bool bSent = SnapHost.Tick(MakeUnitState(GetTickTime(Tick), Start, Tick < SnapTick ? 0.f : 90.f,
		                                               FVector::ZeroVector));
		if (Tick != SnapTick)
		{
			continue;
		}
		TestTrue(TEXT("A snapped yaw is sent"), bSent);
		TestEqual(TEXT("A snapped yaw is one keyframe: no spin is predicted"), SnapHost.LastWirePrediction.NumKeyframes, 1);
		TestNear(*this, TEXT("One measurement across a snap is not used as a turn rate"),
		         SnapHost.LastDecision.YawRateDegreesPerSecond, 0.0, Tolerance);
		TestTrue(TEXT("The measurement itself is reported"), SnapHost.LastDecision.bHasMeasuredYawRate);
	}
	TestEqual(TEXT("A snapped yaw costs one send on top of the first"), SnapHost.NumSends, 2);

	// A real turn is still found: on the second measurement that agrees. Never faster than the unit can turn.
	constexpr float TurnRate = 60.f;
	constexpr float MaxTurnRate = 30.f;
	constexpr int32 SecondMeasurementTick = 2;
	FTestHostSender TurningHost;
	FTestHostSender LimitedHost;
	for (int32 Tick = 0; Tick <= SecondMeasurementTick; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		FRTSUnitMoveState Turning = MakeUnitState(Time, Start, TurnRate * static_cast<float>(Time), FVector::ZeroVector);
		TurningHost.Tick(Turning);
		Turning.MaxTurnRateDegreesPerSecond = MaxTurnRate;
		LimitedHost.Tick(Turning);
		if (Tick == 1)
		{
			TestNear(*this, TEXT("The first measurement of a turn is not used yet"),
			         TurningHost.LastDecision.YawRateDegreesPerSecond, 0.0, Tolerance);
		}
	}
	TestNear(*this, TEXT("The second measurement that agrees is the turn rate"),
	         TurningHost.LastDecision.YawRateDegreesPerSecond, TurnRate, 1.0);
	TestNear(*this, TEXT("A measured turn rate is never faster than the unit turns"),
	         LimitedHost.LastDecision.YawRateDegreesPerSecond, MaxTurnRate, Tolerance);

	// A teleport that also turns the unit: the yaw jumped with it, so nothing is measured across it.
	constexpr int32 TeleportTick = 5;
	FTestHostSender TeleportHost;
	for (int32 Tick = 0; Tick <= TeleportTick; ++Tick)
	{
		FRTSUnitMoveState State = MakeUnitState(GetTickTime(Tick), Start, 0.f, FVector::ZeroVector);
		if (Tick == TeleportTick)
		{
			State.Position = Start + FVector(2000.0, 0.0, 0.0);
			State.YawDegrees = 90.f;
			State.bIsTeleport = true;
		}
		TeleportHost.Tick(State);
	}
	TestFalse(TEXT("Nothing is measured across a teleport"), TeleportHost.LastDecision.bHasMeasuredYawRate);
	TestEqual(TEXT("A unit that stands after a teleport is one keyframe"),
	          TeleportHost.LastWirePrediction.NumKeyframes, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSKeyframeSendBoxCrossingTest, "RTS.Net.Keyframes.SendDecision.WireBoxCrossing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSKeyframeSendBoxCrossingTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSKeyframeSendAckTestsPrivate;
	constexpr int32 NumTicks = 200;
	constexpr int32 MaxAllowedSends = 8;
	FTestHostSender BoxHost;
	const FRTSWirePositionGrid& Grid = BoxHost.Grid;

	// A straight segment from inside the box to outside it: the wire moves its end onto the box, which bends the
	// segment. The prediction gets a keyframe where it crosses, so what is sent is what will be drawn.
	FRTSMovePrediction Leaving;
	Leaving.AddKeyframe(MakeKeyframe(1.0, FVector(99000.0, 0.0, 0.0), 0.f));
	Leaving.AddKeyframe(MakeKeyframe(3.0, FVector(101000.0, 2000.0, 0.0), 40.f));
	FRTSKeyframeSendRules::FitPredictionToWireBox(Leaving, Grid);
	TestEqual(TEXT("A segment that leaves the box gets a keyframe on its surface"), Leaving.NumKeyframes, 3);
	TestNearPosition(*this, TEXT("The keyframe lies where the segment crosses the surface"),
	                 Leaving.Keyframes[1].Position, FVector(100000.0, 1000.0, 0.0), Tolerance);
	TestNear(*this, TEXT("At the time the unit crosses"), Leaving.Keyframes[1].TimeSeconds, 2.0, Tolerance);
	TestNear(*this, TEXT("With the yaw it has there"), Leaving.Keyframes[1].YawDegrees, 20.0, 0.01);

	// A full prediction has no room for one more keyframe: it ends on the surface instead.
	FRTSMovePrediction Full;
	Full.AddKeyframe(MakeKeyframe(1.0, FVector(99000.0, 0.0, 0.0), 0.f));
	Full.AddKeyframe(MakeKeyframe(2.0, FVector(99500.0, 0.0, 0.0), 0.f));
	Full.AddKeyframe(MakeKeyframe(3.0, FVector(99800.0, 0.0, 0.0), 0.f));
	Full.AddKeyframe(MakeKeyframe(5.0, FVector(100200.0, 0.0, 0.0), 0.f));
	FRTSKeyframeSendRules::FitPredictionToWireBox(Full, Grid);
	TestEqual(TEXT("A full prediction stays full"), Full.NumKeyframes, FRTSMovePrediction::MaxKeyframes);
	TestNearPosition(*this, TEXT("A full prediction ends where it crosses the surface"),
	                 Full.Keyframes[FRTSMovePrediction::MaxKeyframes - 1].Position, FVector(100000.0, 0.0, 0.0),
	                 Tolerance);
	TestNear(*this, TEXT("At the time the unit crosses"), Full.GetEndTime(), 4.0, Tolerance);

	// A prediction inside the box, and a grid that was not set up, change nothing.
	FRTSMovePrediction Inside;
	Inside.AddKeyframe(MakeKeyframe(1.0, FVector(0.0, 0.0, 0.0), 0.f));
	Inside.AddKeyframe(MakeKeyframe(3.0, FVector(500.0, 0.0, 0.0), 0.f));
	FRTSKeyframeSendRules::FitPredictionToWireBox(Inside, Grid);
	TestEqual(TEXT("A prediction inside the box is left alone"), Inside.NumKeyframes, 2);
	FRTSMovePrediction NoBox = Leaving;
	FRTSKeyframeSendRules::FitPredictionToWireBox(NoBox, FRTSWirePositionGrid());
	TestEqual(TEXT("Without a box nothing is fitted"), NoBox.NumKeyframes, 3);

	// A ground unit that drives out of the box at an angle: its clamped path slides along the edge. Without the
	// crossing keyframe the client's unit cuts the corner and nearly every tick sends (19 in twenty seconds
	// before; 6 now).
	FTestHostSender LeavingHost;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		const FVector Velocity(400.0, 300.0, 0.0);
		LeavingHost.Tick(MakeUnitStateWithYawRate(Time, FVector(98000.0, 0.0, 0.0) + Velocity * Time, 0.f, Velocity, 0.f));
	}
	TestAtMost(*this, TEXT("A unit that leaves the box at an angle costs a send per prediction length"),
	           LeavingHost.NumSends, MaxAllowedSends);
	TestNear(*this, TEXT("The decision reports how far outside the box the unit is"),
	         LeavingHost.LastDecision.OutsideWireBoxCm, 6000.0, 1.0);

	// An aircraft that dives into the box through its top (16 sends before, 6 now).
	FTestHostSender DivingHost;
	for (int32 Tick = 0; Tick <= NumTicks; ++Tick)
	{
		const double Time = GetTickTime(Tick);
		const FVector Velocity(3000.0, 0.0, -200.0);
		DivingHost.Tick(MakeUnitStateWithYawRate(Time, FVector(-50000.0, 0.0, 27000.0) + Velocity * Time, 0.f, Velocity,
		                                         0.f));
	}
	TestAtMost(*this, TEXT("An aircraft that dives into the box costs a send per prediction length"),
	           DivingHost.NumSends, MaxAllowedSends);
	TestFalse(TEXT("Inside the box the decision no longer reports the unit as outside"),
	          DivingHost.LastDecision.bIsOutsideWireBox);

	// An aircraft that stays 10 m above a box that is too low for it: the client draws it 10 m too low for as
	// long as it flies. Nothing is sent for that, so the decision carries the distance for the caller to see.
	FTestHostSender HighHost;
	HighHost.Tick(MakeUnitStateWithYawRate(0.0, FVector(0.0, 0.0, 26000.0), 0.f, FVector(3000.0, 0.0, 0.0), 0.f));
	TestTrue(TEXT("An aircraft above the box is reported as outside it"), HighHost.LastDecision.bIsOutsideWireBox);
	TestNear(*this, TEXT("The decision reports the height the client cannot be told"),
	         HighHost.LastDecision.OutsideWireBoxCm, 1000.0, Tolerance);
	return true;
}

#endif
