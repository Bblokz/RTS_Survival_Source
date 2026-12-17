// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSHostClockEstimate where the line or the host's time base changes: a jump of the host's stamps,
// samples before the first read, how long a slower route is followed, and a change of the interpolation delay.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSHostClockTestHarness.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSHostClockDiscontinuityTestsPrivate
{
	constexpr double TravelSeconds = 0.05;
	constexpr double SettleSeconds = 5.0;
	// The estimate counts as right when it is this close to the host clock minus the travel time.
	constexpr double RightWithinSeconds = 0.005;
	constexpr double MeasureSeconds = 30.0;

	/**
	 * A settled client whose host then shifts its time stamps. Packets under way are lost with the shift.
	 * @return Seconds until the client's estimate was right again.
	 */
	double RunHostTimeShift(RTSHostClockTestHarness::FClockHarness& Harness, const double ShiftSeconds,
	                        const bool bNotifyClock)
	{
		Harness.Run(SettleSeconds, TravelSeconds, 0.0);
		Harness.HostTimeShiftSeconds = ShiftSeconds;
		Harness.InFlight.Reset();
		if (bNotifyClock)
		{
			Harness.Clock.NotifyHostTimeDiscontinuity();
		}
		Harness.ResetStats();
		return Harness.RunAndMeasureSettleSeconds(MeasureSeconds, TravelSeconds, TravelSeconds, RightWithinSeconds);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockDiscontinuityTest, "RTS.Net.Keyframes.HostClock.HostTimeDiscontinuity",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockDiscontinuityTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	using namespace RTSHostClockDiscontinuityTestsPrivate;
	// A hitch on the host took 0.3 s out of its time stamps. Below the snap threshold: without the notice the
	// estimate would creep after it for seconds.
	constexpr double SmallShiftBackSeconds = -0.3;
	constexpr double MaxSecondsWrongAfterSmallShift = 1.0;
	FClockHarness SmallShift;
	const double HoldLimit = SmallShift.Clock.GetSettings().MaxBackwardHoldSeconds + FrameSeconds + Tolerance;
	const double SecondsWrong = RunHostTimeShift(SmallShift, SmallShiftBackSeconds, true);
	TestAtMost(*this, TEXT("After a notified small jump back the estimate is right again quickly"), SecondsWrong,
	           MaxSecondsWrongAfterSmallShift);
	TestTrue(TEXT("A notified jump back never moves the host time back"), SmallShift.SmallestHostStep >= 0.0);
	TestTrue(TEXT("A notified jump back never moves the render time back"), SmallShift.SmallestRenderStep >= 0.0);
	TestAtMost(*this, TEXT("A notified jump back holds the clock no longer than the hold limit"),
	           SmallShift.LongestStallSeconds, HoldLimit);

	// A jump forward is taken over at once.
	constexpr double ShiftForwardSeconds = 10.0;
	constexpr double MaxSecondsWrongAfterForwardShift = 0.2;
	FClockHarness ForwardShift;
	TestAtMost(*this, TEXT("After a notified jump forward the estimate is right with the next packet"),
	           RunHostTimeShift(ForwardShift, ShiftForwardSeconds, true), MaxSecondsWrongAfterForwardShift);

	// A large jump back cannot be right soon without going back in time: the answers hold, then run slowly. Such a
	// jump is a new time base and wants Reset; here only "never back, never frozen for long" is promised.
	constexpr double LargeShiftBackSeconds = -10.0;
	FClockHarness LargeShift;
	RunHostTimeShift(LargeShift, LargeShiftBackSeconds, true);
	TestTrue(TEXT("A large jump back never moves the host time back"), LargeShift.SmallestHostStep >= 0.0);
	TestAtMost(*this, TEXT("A large jump back holds the clock no longer than the hold limit"),
	           LargeShift.LongestStallSeconds, HoldLimit);
	TestNear(*this, TEXT("After a large jump back the clock has caught up within the measured time"),
	         LargeShift.GetLag(), TravelSeconds, RightWithinSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockSamplesBeforeFirstReadTest,
                                 "RTS.Net.Keyframes.HostClock.SamplesBeforeFirstRead",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockSamplesBeforeFirstReadTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	// Two packets arrive in the frame before the first read: a slow one (0.45 s under way) and a fast one (0.05 s).
	constexpr double LocalArrival = 100.45;
	constexpr double SlowStamp = 10.0;
	constexpr double FastStamp = 10.4;
	constexpr double FirstReadLocal = 100.5;
	FRTSHostClockEstimate Clock;
	Clock.AddSample(SlowStamp, LocalArrival);
	Clock.AddSample(FastStamp, LocalArrival);
	// The fast packet is the better one: the first answer is built on it, not slewed towards it from the slow one.
	TestNear(*this, TEXT("The first answer uses the best sample so far"), Clock.GetHostTime(FirstReadLocal),
	         FastStamp + (FirstReadLocal - LocalArrival), Tolerance);
	TestNear(*this, TEXT("The applied offset starts on the target"), Clock.GetAppliedOffset(),
	         Clock.GetTargetOffset(), Tolerance);

	// More packets in one window than the clock holds: the oldest go, the answer stays right.
	constexpr int32 NumBurstPackets = 200;
	constexpr double BurstIntervalSeconds = 0.001;
	FRTSHostClockEstimate BurstClock;
	for (int32 Packet = 0; Packet < NumBurstPackets; ++Packet)
	{
		const double Local = LocalArrival + Packet * BurstIntervalSeconds;
		BurstClock.AddSample(Local - 90.0, Local);
	}
	TestEqual(TEXT("The clock holds no more samples than its capacity"), BurstClock.GetNumSamples(),
	          FRTSHostClockEstimate::MaxSamples);
	TestNear(*this, TEXT("A burst of packets leaves the estimate right"), BurstClock.GetTargetOffset(), -90.0,
	         Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockLatencyRiseDurationTest,
                                 "RTS.Net.Keyframes.HostClock.LatencyRiseDuration",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockLatencyRiseDurationTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	using namespace RTSHostClockDiscontinuityTestsPrivate;
	constexpr double SlowTravelSeconds = 0.15;
	constexpr double RiseMeasureSeconds = 10.0;
	// The sample window (2 s) for the fast samples to leave, then 0.1 s at the slew rate (2 s), with some room.
	constexpr double MaxRiseSeconds = 4.5;
	constexpr double SparsePacketIntervalSeconds = 0.5;

	FClockHarness Harness;
	Harness.Run(SettleSeconds, TravelSeconds, 0.0);
	const double RiseSeconds = Harness.RunAndMeasureSettleSeconds(RiseMeasureSeconds, SlowTravelSeconds,
	                                                              SlowTravelSeconds, RightWithinSeconds);
	TestAtMost(*this, TEXT("A route that became 100 ms slower is followed within the window plus the slew"),
	           RiseSeconds, MaxRiseSeconds);
	TestTrue(TEXT("Following a slower route takes time: the fast samples must leave the window first"),
	         RiseSeconds > Harness.Clock.GetSettings().SampleWindowSeconds);

	// The window is in seconds, so few packets per second take no longer.
	FClockHarness SparseHarness;
	SparseHarness.PacketIntervalSeconds = SparsePacketIntervalSeconds;
	SparseHarness.Run(SettleSeconds, TravelSeconds, 0.0);
	TestAtMost(*this, TEXT("With two packets per second a slower route is followed as quickly"),
	           SparseHarness.RunAndMeasureSettleSeconds(RiseMeasureSeconds, SlowTravelSeconds, SlowTravelSeconds,
	                                                    RightWithinSeconds),
	           MaxRiseSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockDelayChangeTest, "RTS.Net.Keyframes.HostClock.DelayChangeIsSlewed",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockDelayChangeTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	using namespace RTSHostClockDiscontinuityTestsPrivate;
	constexpr double ShortDelaySeconds = 0.1;
	constexpr double LongDelaySeconds = 0.3;
	// 0.2 s of change at the delay slew rate of 0.1 takes two seconds.
	constexpr double ChangeSeconds = 4.0;
	FClockHarness Harness;
	const double DelaySlewRate = Harness.Clock.GetSettings().DelaySlewRate;
	Harness.Run(SettleSeconds, TravelSeconds, 0.0);

	// A longer delay: the render time runs a little slower for a while. It does not stand still.
	Harness.ResetStats();
	Harness.Clock.SetInterpolationDelay(LongDelaySeconds);
	Harness.Run(ChangeSeconds, TravelSeconds, 0.0);
	TestTrue(TEXT("While the delay grows the render time keeps running"),
	         Harness.SmallestRenderStep >= FrameSeconds * (1.0 - DelaySlewRate) - Tolerance);
	TestNear(*this, TEXT("The render time ends up the new delay behind"),
	         Harness.LastHostTime - Harness.LastRenderTime, LongDelaySeconds, Tolerance);
	TestNear(*this, TEXT("The delay in use has reached the delay asked for"),
	         Harness.Clock.GetAppliedInterpolationDelay(), LongDelaySeconds, Tolerance);

	// A shorter delay: the render time runs a little faster for a while. It does not jump.
	Harness.ResetStats();
	Harness.Clock.SetInterpolationDelay(ShortDelaySeconds);
	Harness.Run(ChangeSeconds, TravelSeconds, 0.0);
	TestAtMost(*this, TEXT("While the delay shrinks the render time does not jump"), Harness.LargestRenderStep,
	           FrameSeconds * (1.0 + DelaySlewRate) + Tolerance);
	TestNear(*this, TEXT("The render time ends up the shorter delay behind"),
	         Harness.LastHostTime - Harness.LastRenderTime, ShortDelaySeconds, Tolerance);
	return true;
}

#endif
