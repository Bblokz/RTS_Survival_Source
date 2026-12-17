// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the heartbeat schedule of the state channel (FRTSNetHeartbeatSchedule): how many clock stamps a second
// a host sends at high and low frame rates, that a late frame is made up without a burst, and that a batch
// that carried other data counts as the heartbeat.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetHeartbeatSchedule.h"

namespace RTSNetHeartbeatScheduleTestsPrivate
{
	constexpr double StartSeconds = 16.0;
	constexpr int32 RunSeconds = 20;

	struct FHostRun
	{
		int32 NumSent = 0;
		double LargestGapSeconds = 0.0;
	};

	/** A host that asks the schedule once per frame for 20 seconds and sends whenever a batch is due. */
	FHostRun RunHost(const int32 FramesPerSecond)
	{
		FRTSNetHeartbeatSchedule Schedule;
		FHostRun Run;
		for (int32 Frame = 0; Frame <= RunSeconds * FramesPerSecond; ++Frame)
		{
			const double NowSeconds = StartSeconds + static_cast<double>(Frame) / FramesPerSecond;
			if (not Schedule.GetIsDue(NowSeconds))
			{
				continue;
			}
			if (Schedule.GetHasSent())
			{
				Run.LargestGapSeconds = FMath::Max(Run.LargestGapSeconds, NowSeconds - Schedule.GetLastSentSeconds());
			}
			Schedule.NoteSent(NowSeconds);
			++Run.NumSent;
		}
		return Run;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHeartbeatRatesTest, "RTS.Net.State.Heartbeat.StampsPerSecond",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHeartbeatRatesTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetHeartbeatScheduleTestsPrivate;
	// Counts from the independent Python model (scratchpad netstate_heartbeat_model.py), 20 s each. The interval
	// of 0.066 s gives 15.15 a second whenever a frame is shorter than it: counted from the time a batch went
	// out instead of from when it was due, 21 frames a second would give 10.5 and 60 would give 12.
	// A frame can fall on a due time to the last bit, so these two allow one batch either way.
	const FHostRun At60 = RunHost(60);
	TestTrue(*FString::Printf(TEXT("60 frames a second: 304 batches in 20 s, got %d"), At60.NumSent),
	         At60.NumSent >= 303 && At60.NumSent <= 305);
	TestTrue(TEXT("60 frames a second: never more than an interval and a frame apart"),
	         At60.LargestGapSeconds <= 0.066 + 1.0 / 60.0 + 1.e-9);
	const FHostRun At21 = RunHost(21);
	TestTrue(*FString::Printf(TEXT("21 frames a second: 304 batches in 20 s, got %d"), At21.NumSent),
	         At21.NumSent >= 303 && At21.NumSent <= 305);
	TestTrue(TEXT("21 frames a second: never more than two frames apart"),
	         At21.LargestGapSeconds <= 2.0 / 21.0 + 1.e-9);

	// Frames longer than the interval: one batch per frame, the first frame included.
	const FHostRun At10 = RunHost(10);
	TestEqual(TEXT("10 frames a second: every frame"), At10.NumSent, 201);
	TestEqual(TEXT("10 frames a second: a frame apart"), At10.LargestGapSeconds, 0.1, 1.e-9);
	const FHostRun At5 = RunHost(5);
	TestEqual(TEXT("5 frames a second: every frame, the 5 a second the clock needs"), At5.NumSent, 101);
	TestEqual(TEXT("5 frames a second: a frame apart"), At5.LargestGapSeconds, 0.2, 1.e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHeartbeatRulesTest, "RTS.Net.State.Heartbeat.DueRules",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHeartbeatRulesTest::RunTest(const FString& Parameters)
{
	// An interval of 1/16 s and times in multiples of 1/64 s, which a double holds exactly.
	constexpr double Interval = 0.0625;
	FRTSNetHeartbeatSchedule Schedule;
	TestEqual(TEXT("The default interval"), Schedule.GetIntervalSeconds(), 0.066, 1.e-12);
	Schedule.SetInterval(Interval);
	TestTrue(TEXT("Due before anything was sent"), Schedule.GetIsDue(16.0));
	TestFalse(TEXT("Nothing sent yet"), Schedule.GetHasSent());
	// A heartbeat that could not go out is not told to the schedule: it stays due.
	TestTrue(TEXT("Still due a frame later"), Schedule.GetIsDue(16.015625));

	Schedule.NoteSent(16.0);
	TestTrue(TEXT("Sent"), Schedule.GetHasSent());
	TestEqual(TEXT("When it went out"), Schedule.GetLastSentSeconds(), 16.0, 1.e-12);
	TestFalse(TEXT("Not due before the interval is over"), Schedule.GetIsDue(16.046875));
	TestTrue(TEXT("Due when the interval is over"), Schedule.GetIsDue(16.0625));

	// Sent a 64th late: the next one is due an interval after the due time, not after the send.
	Schedule.NoteSent(16.078125);
	TestFalse(TEXT("Not due before the second interval is over"), Schedule.GetIsDue(16.109375));
	TestTrue(TEXT("The late frame is made up"), Schedule.GetIsDue(16.125));

	// A stall of five seconds: one batch, and the next an interval after it, not a burst.
	Schedule.NoteSent(21.0);
	TestFalse(TEXT("No second batch right after a stall"), Schedule.GetIsDue(21.015625));
	TestFalse(TEXT("Nor just before the interval is over"), Schedule.GetIsDue(21.046875));
	TestTrue(TEXT("An interval after the stall"), Schedule.GetIsDue(21.0625));

	// A batch that went out early because it carried other data: its stamp counts, the interval starts again.
	Schedule.NoteSent(21.0625);
	TestFalse(TEXT("Not due yet"), Schedule.GetIsDue(21.09375));
	Schedule.NoteSent(21.09375);
	TestFalse(TEXT("The early batch moved the due time"), Schedule.GetIsDue(21.125));
	TestTrue(TEXT("Due an interval after the early batch"), Schedule.GetIsDue(21.15625));

	Schedule.SetInterval(0.0);
	TestEqual(TEXT("An interval of zero is refused"), Schedule.GetIntervalSeconds(), 0.066, 1.e-12);
	Schedule.SetInterval(std::numeric_limits<double>::quiet_NaN());
	TestEqual(TEXT("An interval that is not a number is refused"), Schedule.GetIntervalSeconds(), 0.066, 1.e-12);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
