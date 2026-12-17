// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSHostClockEstimate where the line or the host's time base changes: a jump of the host's stamps with
// a packet of the old base still under way, the epoch of the stamps, samples before the first read, how long a
// slower route is followed, and a change of the interpolation delay.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSHostClockTestHarness.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

namespace RTSHostClockDiscontinuityTestsPrivate
{
	constexpr double TravelSeconds = 0.05;
	constexpr double SettleSeconds = 5.0;
	// Ends 20 ms after a packet was sent, with 50 ms of travel: that packet is under way when the host's time
	// base changes and arrives after it, stamped on the old base.
	constexpr double SettleWithPacketUnderWaySeconds = 5.02;
	// The estimate counts as right when it is this close to the host clock minus the travel time.
	constexpr double RightWithinSeconds = 0.005;
	constexpr double MeasureSeconds = 30.0;
	constexpr uint8 EpochAfterShift = 1;

	/**
	 * A settled client whose host then shifts its time stamps while a packet stamped before the shift is still
	 * under way.
	 * @param bHostCountsEpoch Whether the host stamps with a new epoch from the shift on.
	 * @param bNotifyClock Whether the client is told of the new epoch before any packet of it arrives.
	 * @return Seconds until the client's estimate was right again.
	 */
	double RunHostTimeShift(RTSHostClockTestHarness::FClockHarness& Harness, const double ShiftSeconds,
	                        const bool bHostCountsEpoch, const bool bNotifyClock)
	{
		Harness.Run(SettleWithPacketUnderWaySeconds, TravelSeconds, 0.0);
		Harness.HostTimeShiftSeconds = ShiftSeconds;
		Harness.HostTimeEpoch = bHostCountsEpoch ? EpochAfterShift : Harness.HostTimeEpoch;
		if (bNotifyClock)
		{
			Harness.Clock.NotifyHostTimeDiscontinuity(EpochAfterShift);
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
	// A hitch on the host took 0.3 s out of its time stamps. Below the snap threshold: followed slowly it takes
	// 7.9 s, and a packet of the old base that arrives after a bare "forget the samples" seeds the clock wrong
	// again. With the epoch in the stamp the old packet cannot do that: measured 0.47 s.
	constexpr double SmallShiftBackSeconds = -0.3;
	constexpr double MaxSecondsWrongAfterSmallShift = 0.75;
	FClockHarness SmallShift;
	const double HoldLimit = SmallShift.Clock.GetSettings().MaxBackwardHoldSeconds + FrameSeconds + Tolerance;
	const double SecondsWrong = RunHostTimeShift(SmallShift, SmallShiftBackSeconds, true, false);
	TestEqual(TEXT("The packet stamped before the jump arrived before the new epoch and was taken"),
	          SmallShift.NumRefusedPackets, 0);
	TestAtMost(*this, TEXT("After a small jump back with a new epoch the estimate is right again quickly"),
	           SecondsWrong, MaxSecondsWrongAfterSmallShift);
	TestTrue(TEXT("A small jump back never moves the host time back"), SmallShift.SmallestHostStep >= 0.0);
	TestTrue(TEXT("A small jump back never moves the render time back"), SmallShift.SmallestRenderStep >= 0.0);
	TestAtMost(*this, TEXT("A small jump back holds the clock no longer than the hold limit"),
	           SmallShift.LongestStallSeconds, HoldLimit);
	TestFalse(TEXT("A small jump back is not a new time base for the timelines"), SmallShift.Clock.ConsumeDidReset());
	TestEqual(TEXT("The clock reports the epoch of the stamps in use"),
	          static_cast<int32>(SmallShift.Clock.GetHostTimeEpoch()), static_cast<int32>(EpochAfterShift));

	// The client is told of the new epoch before a packet of it arrives: the packet of the old base that was
	// under way is refused instead of seeding the clock.
	FClockHarness NotifiedShift;
	TestAtMost(*this, TEXT("After a notified small jump back the estimate is right again quickly"),
	           RunHostTimeShift(NotifiedShift, SmallShiftBackSeconds, true, true), MaxSecondsWrongAfterSmallShift);
	TestEqual(TEXT("The packet of the old epoch that arrived after the notice was refused"),
	          NotifiedShift.NumRefusedPackets, 1);
	TestTrue(TEXT("A notified jump back never moves the host time back"), NotifiedShift.SmallestHostStep >= 0.0);

	// A jump forward is taken over at once (measured 0.13 s: the next packet).
	constexpr double ShiftForwardSeconds = 10.0;
	constexpr double MaxSecondsWrongAfterLargeShift = 0.2;
	FClockHarness ForwardShift;
	TestAtMost(*this, TEXT("After a jump forward the estimate is right with the next packet"),
	           RunHostTimeShift(ForwardShift, ShiftForwardSeconds, true, false), MaxSecondsWrongAfterLargeShift);
	TestFalse(TEXT("A jump forward is not reported as a jump back"), ForwardShift.Clock.ConsumeDidReset());

	// A large jump back is a new time base. Holding and creeping would show a frozen, then slow picture for
	// twice the jump (measured 21.8 s for 10 s); instead the answers go back at once and the owner is told.
	constexpr double LargeShiftBackSeconds = -10.0;
	constexpr double AlmostTheWholeShift = -9.0;
	FClockHarness LargeShift;
	TestAtMost(*this, TEXT("After a large jump back the estimate is right with the next packet"),
	           RunHostTimeShift(LargeShift, LargeShiftBackSeconds, true, false), MaxSecondsWrongAfterLargeShift);
	TestTrue(TEXT("After a large jump back the answers went back to the new time base"),
	         LargeShift.SmallestHostStep < AlmostTheWholeShift && LargeShift.SmallestRenderStep < AlmostTheWholeShift);
	TestTrue(TEXT("A large jump back is reported to the owner"), LargeShift.Clock.ConsumeDidReset());
	TestFalse(TEXT("It is reported once"), LargeShift.Clock.ConsumeDidReset());
	TestAtMost(*this, TEXT("A large jump back does not freeze the clock"), LargeShift.LongestStallSeconds, HoldLimit);

	// The host jumped back without counting its epoch (a mistake of the caller): the old samples have to leave
	// the window first, then the same happens. Measured 2.03 s.
	constexpr double MaxSecondsWrongWithoutEpoch = 3.0;
	FClockHarness UnannouncedShift;
	TestAtMost(*this, TEXT("A large jump back without a new epoch is still found after the sample window"),
	           RunHostTimeShift(UnannouncedShift, LargeShiftBackSeconds, false, false), MaxSecondsWrongWithoutEpoch);
	TestTrue(TEXT("It is reported to the owner too"), UnannouncedShift.Clock.ConsumeDidReset());

	// With the backward jump limit switched off the answers never go back, whatever the stamps do.
	FClockHarness NeverBack;
	FRTSHostClockSettings NeverBackSettings;
	NeverBackSettings.MaxBackwardJumpSeconds = 0.0;
	NeverBack.Clock.SetSettings(NeverBackSettings);
	RunHostTimeShift(NeverBack, LargeShiftBackSeconds, true, false);
	TestTrue(TEXT("Without a backward jump limit the host time never goes back"), NeverBack.SmallestHostStep >= 0.0);
	TestFalse(TEXT("Without a backward jump limit nothing is reported"), NeverBack.Clock.ConsumeDidReset());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockEpochTest, "RTS.Net.Keyframes.HostClock.EpochOrdersStamps",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockEpochTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	constexpr double LocalArrival = 100.0;
	constexpr double OldBaseStamp = 500.0;
	constexpr double NewBaseStamp = 20.0;
	constexpr uint8 OldEpoch = 7;
	constexpr uint8 NewEpoch = 8;
	constexpr uint8 LastEpoch = 255;
	FRTSHostClockEstimate Clock;
	TestTrue(TEXT("The first stamp is taken whatever its epoch"), Clock.AddSample(OldEpoch, OldBaseStamp, LocalArrival));
	TestTrue(TEXT("A stamp of a newer epoch is taken"), Clock.AddSample(NewEpoch, NewBaseStamp, LocalArrival + 0.1));
	TestEqual(TEXT("A newer epoch forgets the samples of the old one"), Clock.GetNumSamples(), 1);
	TestNear(*this, TEXT("The estimate is on the new epoch's time base at once"), Clock.GetTargetOffset(),
	         NewBaseStamp - (LocalArrival + 0.1), Tolerance);
	TestFalse(TEXT("A late stamp of the old epoch is refused"),
	          Clock.AddSample(OldEpoch, OldBaseStamp + 0.2, LocalArrival + 0.2));
	TestEqual(TEXT("A refused stamp adds no sample"), Clock.GetNumSamples(), 1);
	TestNear(*this, TEXT("A refused stamp leaves the estimate alone"), Clock.GetTargetOffset(),
	         NewBaseStamp - (LocalArrival + 0.1), Tolerance);

	// A notice of an epoch that is not newer changes nothing.
	Clock.NotifyHostTimeDiscontinuity(OldEpoch);
	Clock.NotifyHostTimeDiscontinuity(NewEpoch);
	TestEqual(TEXT("A notice of the epoch in use, or an older one, keeps the samples"), Clock.GetNumSamples(), 1);

	// The epoch wraps at 256: 0 comes after 255.
	FRTSHostClockEstimate WrapClock;
	WrapClock.AddSample(LastEpoch, OldBaseStamp, LocalArrival);
	TestTrue(TEXT("Epoch 0 after 255 is newer"), WrapClock.AddSample(0, NewBaseStamp, LocalArrival + 0.1));
	TestFalse(TEXT("Epoch 255 after 0 is older"), WrapClock.AddSample(LastEpoch, OldBaseStamp, LocalArrival + 0.2));

	// A travel time that rises by more than the backward jump limit looks like a new time base and is treated
	// as one: the limit must lie above any rise the line can show.
	constexpr double FastTravelSeconds = 0.05;
	constexpr double StalledTravelSeconds = 2.0;
	FClockHarness Harness;
	Harness.Run(3.0, FastTravelSeconds, 0.0);
	Harness.ResetStats();
	Harness.Run(12.0, StalledTravelSeconds, 0.0);
	TestNear(*this, TEXT("After a rise of 2 s the estimate is on the new travel time"), Harness.GetLag(),
	         StalledTravelSeconds, 0.001);
	TestTrue(TEXT("A rise above the backward jump limit moves the answers back"), Harness.SmallestHostStep < -1.0);
	TestTrue(TEXT("A rise above the backward jump limit is reported"), Harness.Clock.ConsumeDidReset());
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
	Clock.AddSample(0, SlowStamp, LocalArrival);
	Clock.AddSample(0, FastStamp, LocalArrival);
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
		BurstClock.AddSample(0, Local - 90.0, Local);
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
