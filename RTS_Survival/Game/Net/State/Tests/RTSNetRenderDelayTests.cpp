// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the client's render delay rule (FRTSNetRenderDelayRule) and the windows the scale checks read
// (FRTSNetWaitWindow, FRTSNetCostWindow): that a clean line keeps the fixed delay to the digit, that a jittery
// line is drawn behind by what covers 95% of its batches plus the margin, never by more than the cap, that the
// delay falls again one window after the line became steady, and that the windows report the stretch that is
// over. Every time is a fake clock.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include <limits>
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/Game/Net/State/RTSNetPassStats.h"
#include "RTS_Survival/Game/Net/State/RTSNetRenderDelayRule.h"

namespace RTSNetRenderDelayTestsPrivate
{
	// 30 batches a second, as a channel with a few moving units sends.
	constexpr double BatchIntervalSeconds = 1.0 / 30.0;

	/**
	 * Feeds batches for a while and asks the rule once per batch, as a frame would.
	 * @param LatenessCycle The lateness of the batches in turn; they repeat.
	 * @return How often the wanted delay changed.
	 */
	int32 Feed(FRTSNetRenderDelayRule& Rule, double& InOutNowSeconds, const double ForSeconds,
	           const TArray<double>& LatenessCycle)
	{
		int32 NumChanges = 0;
		const int32 NumBatches = FMath::RoundToInt32(ForSeconds / BatchIntervalSeconds);
		for (int32 Batch = 0; Batch < NumBatches; ++Batch)
		{
			InOutNowSeconds += BatchIntervalSeconds;
			Rule.AddSample(InOutNowSeconds, LatenessCycle[Batch % LatenessCycle.Num()]);
			NumChanges += Rule.Update(InOutNowSeconds) ? 1 : 0;
		}
		return NumChanges;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRenderDelayRuleTest, "RTS.Net.State.RenderDelay.FollowsJitter",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRenderDelayRuleTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRenderDelayTestsPrivate;
	FRTSNetRenderDelayRule Rule;
	double NowSeconds = 100.0;
	TestEqual(TEXT("before any batch: the fixed delay"), Rule.GetWantedDelaySeconds(), FRTSNetRenderDelayRule::MinDelaySeconds);

	// A clean line: batches arrive within a frame or two of the fastest. Nothing changes, to the digit.
	const TArray<double> CleanLine = {0.0, 0.004, 0.012, 0.001, 0.02, 0.007, 0.0, 0.016, 0.003, 0.009};
	TestEqual(TEXT("changes on a clean line"), Feed(Rule, NowSeconds, 20.0, CleanLine), 0);
	TestEqual(TEXT("delay on a clean line"), Rule.GetWantedDelaySeconds(), FRTSNetRenderDelayRule::MinDelaySeconds);
	// Up to 50 ms late still fits the fixed delay with the margin.
	const TArray<double> FiftyLate = {0.0, 0.05, 0.02, 0.05, 0.01, 0.04};
	TestEqual(TEXT("changes with batches up to 50 ms late"), Feed(Rule, NowSeconds, 10.0, FiftyLate), 0);

	// Jitter: lateness spread evenly from 0 to 142.5 ms in 20 values. 95% of the batches the rule holds are no
	// later than 135 or 142.5 ms, depending on where in the cycle its window start; with the margin of
	// 50 ms and the step that is 190 or 200 ms.
	TArray<double> Jitter;
	for (int32 Step = 0; Step < 20; ++Step)
	{
		// Not in rising order: the order must not matter.
		Jitter.Add(0.0075 * ((Step * 7) % 20));
	}
	const int32 NumRises = Feed(Rule, NowSeconds, 10.0, Jitter);
	TestTrue(TEXT("the delay rose in a few steps, not with every batch"), NumRises >= 1 && NumRises <= 10);
	TestTrue(TEXT("delay under jitter of 0 to 142.5 ms"),
	         Rule.GetWantedDelaySeconds() >= 0.19 - 1e-9 && Rule.GetWantedDelaySeconds() <= 0.2 + 1e-9);
	TestTrue(TEXT("the lateness it covers"), Rule.GetLatenessSeconds() >= 0.135 - 1e-6 && Rule.GetLatenessSeconds() <= 0.1425 + 1e-6);
	TestEqual(TEXT("steady jitter: no more changes"), Feed(Rule, NowSeconds, 10.0, Jitter), 0);

	// A line worse than the cap can cover: the cap, not more.
	const TArray<double> Awful = {0.0, 0.5, 0.3, 0.6, 0.45, 0.2};
	Feed(Rule, NowSeconds, 10.0, Awful);
	TestTrue(TEXT("the delay is capped"),
	         FMath::IsNearlyEqual(Rule.GetWantedDelaySeconds(), FRTSNetRenderDelayRule::MaxDelaySeconds, 1e-9));

	// The line is clean again: after the window forgot the late batches the delay is the fixed one again.
	Feed(Rule, NowSeconds, FRTSNetRenderDelayRule::WindowSeconds - 1.0, CleanLine);
	TestTrue(TEXT("late batches still count within the window"),
	         Rule.GetWantedDelaySeconds() > FRTSNetRenderDelayRule::MinDelaySeconds + 0.05);
	Feed(Rule, NowSeconds, 2.0, CleanLine);
	TestEqual(TEXT("delay one window after the line became clean"), Rule.GetWantedDelaySeconds(),
	          FRTSNetRenderDelayRule::MinDelaySeconds);

	// One batch in fifty that is very late (a single reordered packet) is not followed: 95% are on time.
	TArray<double> RareOutlier;
	RareOutlier.Init(0.005, 50);
	RareOutlier[17] = 0.25;
	TestEqual(TEXT("a rare late batch changes nothing"), Feed(Rule, NowSeconds, 12.0, RareOutlier), 0);

	// A frame of the client that took half a second: the 15 batches that queued meanwhile are read at once,
	// the oldest half a second late. Three such frames in the window would be 45 late batches, far more
	// than the 5% the rule looks past; with the client's own frame taken off, none of them is late.
	for (int32 Hitch = 0; Hitch < 3; ++Hitch)
	{
		constexpr double HitchSeconds = 0.5;
		NowSeconds += HitchSeconds;
		for (int32 Batch = 0; Batch < 15; ++Batch)
		{
			Rule.AddSample(NowSeconds, HitchSeconds - Batch * BatchIntervalSeconds, HitchSeconds);
		}
		TestFalse(TEXT("batches read late by the client's own long frame change nothing"), Rule.Update(NowSeconds));
		TestEqual(TEXT("changes in the second after a long frame"), Feed(Rule, NowSeconds, 1.0, RareOutlier), 0);
	}
	// The same batches counted as the line's lateness would have raised the delay: the frame is what is taken off.
	FRTSNetRenderDelayRule NoDiscount;
	double NoDiscountNow = 500.0;
	Feed(NoDiscount, NoDiscountNow, 2.0, RareOutlier);
	NoDiscountNow += 0.5;
	for (int32 Batch = 0; Batch < 15; ++Batch)
	{
		NoDiscount.AddSample(NoDiscountNow, 0.5 - Batch * BatchIntervalSeconds);
	}
	TestTrue(TEXT("without the frame taken off the same batches raise the delay"),
	         NoDiscount.Update(NoDiscountNow) && NoDiscount.GetWantedDelaySeconds() > 0.25);

	// A client that joins (smoke run s5_small): the socket is read three times while the map finishes loading,
	// 0.4 s apart, before the first frame; each read finds batches up to 0.4 s old. Then frames run at 16 ms on
	// a clean line. Nothing of the loading may count: the delay stays that of a clean line throughout.
	FRTSNetRenderDelayRule Joining;
	double JoinNow = 50.0;
	int32 JoinChanges = 0;
	for (int32 Read = 0; Read < 3; ++Read)
	{
		JoinNow += 0.4;
		for (int32 Batch = 0; Batch < 8; ++Batch)
		{
			Joining.AddSampleOfFrame(JoinNow, 0.4 - Batch * BatchIntervalSeconds);
		}
		JoinChanges += Joining.Update(JoinNow) ? 1 : 0;
	}
	// The first frame comes 1.2 s after the last read and reads what queued meanwhile; so does the second.
	for (int32 Frame = 0; Frame < 2; ++Frame)
	{
		JoinNow += Frame == 0 ? 1.2 : 0.06;
		for (int32 Batch = 0; Batch < 20; ++Batch)
		{
			Joining.AddSampleOfFrame(JoinNow, FMath::Max(1.0 - Batch * BatchIntervalSeconds, 0.0));
		}
		Joining.NoteFrame(JoinNow + 0.01);
		JoinChanges += Joining.Update(JoinNow + 0.01) ? 1 : 0;
	}
	constexpr double JoinFrameSeconds = 0.016;
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		JoinNow += JoinFrameSeconds;
		// A batch every third frame, read up to a frame after it arrived.
		if (Frame % 3 == 0)
		{
			Joining.AddSampleOfFrame(JoinNow, 0.012);
		}
		Joining.NoteFrame(JoinNow + 0.004);
		JoinChanges += Joining.Update(JoinNow + 0.004) ? 1 : 0;
	}
	TestEqual(TEXT("changes of the delay while and after a client joins on a clean line"), JoinChanges, 0);
	TestEqual(TEXT("delay after a join on a clean line"), Joining.GetWantedDelaySeconds(),
	          FRTSNetRenderDelayRule::MinDelaySeconds);
	// A long frame later in the match: the batches it kept waiting are measured from the frame before the last.
	JoinNow += 0.5;
	for (int32 Batch = 0; Batch < 15; ++Batch)
	{
		Joining.AddSampleOfFrame(JoinNow, 0.5 - Batch * BatchIntervalSeconds);
	}
	Joining.NoteFrame(JoinNow + 0.004);
	TestFalse(TEXT("a long frame of a client that notes its frames changes nothing"), Joining.Update(JoinNow + 0.004));
	// With frames running, a line that really is 200 ms late now and then is still followed.
	int32 LateLineChanges = 0;
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		JoinNow += JoinFrameSeconds;
		if (Frame % 3 == 0)
		{
			Joining.AddSampleOfFrame(JoinNow, Frame % 12 == 0 ? 0.2 : 0.01);
		}
		Joining.NoteFrame(JoinNow + 0.004);
		LateLineChanges += Joining.Update(JoinNow + 0.004) ? 1 : 0;
	}
	// 200 ms plus the margin. Neither frame was a hitch.
	TestTrue(TEXT("a late line is followed by a client that notes its frames"),
	         LateLineChanges >= 1 && Joining.GetWantedDelaySeconds() >= 0.21 && Joining.GetWantedDelaySeconds() <= 0.25);

	// A value that is no lateness (a stall, a number that is none) is left out.
	Rule.AddSample(NowSeconds, 5.0);
	Rule.AddSample(NowSeconds, std::numeric_limits<double>::quiet_NaN());
	Rule.AddSample(std::numeric_limits<double>::infinity(), 0.2);
	NowSeconds += 1.0;
	TestFalse(TEXT("values that are no lateness change nothing"), Rule.Update(NowSeconds));

	// A few batches say nothing about a line.
	FRTSNetRenderDelayRule Fresh;
	double FreshNow = 10.0;
	for (int32 Batch = 0; Batch < FRTSNetRenderDelayRule::MinSamples - 1; ++Batch)
	{
		FreshNow += BatchIntervalSeconds;
		Fresh.AddSample(FreshNow, 0.2);
	}
	FreshNow += 1.0;
	TestFalse(TEXT("too few batches change nothing"), Fresh.Update(FreshNow));
	Fresh.AddSample(FreshNow, 0.2);
	TestTrue(TEXT("enough batches do"), Fresh.Update(FreshNow + 1.0));
	TestTrue(TEXT("200 ms late with the margin"), FMath::IsNearlyEqual(Fresh.GetWantedDelaySeconds(), 0.25, 1e-9));

	// Switched off: the fixed delay whatever arrives.
	FRTSNetRenderDelayRule Fixed;
	Fixed.SetIsAdaptive(false);
	double FixedNow = 10.0;
	TestEqual(TEXT("changes of the fixed rule"), Feed(Fixed, FixedNow, 10.0, Awful), 0);
	TestEqual(TEXT("delay of the fixed rule"), Fixed.GetWantedDelaySeconds(), FRTSNetRenderDelayRule::MinDelaySeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPassStatsWindowsTest, "RTS.Net.State.PassStats.Windows",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPassStatsWindowsTest::RunTest(const FString& Parameters)
{
	// Waits: two stretches of a second.
	FRTSNetWaitWindow Waits;
	Waits.BeginPass(10.0);
	Waits.NoteSent(0.0, false);
	Waits.NoteSent(0.2, true);
	Waits.NoteSent(0.3, true);
	Waits.NoteUnsent(0.4);
	Waits.NoteUnsent(0.1);
	TestEqual(TEXT("no stretch is over yet"), static_cast<int32>(Waits.GetNumStretchesClosed()), 0);
	TestEqual(TEXT("the last stretch is empty until one is over"), Waits.GetLast().NumSent, 0);
	Waits.BeginPass(10.5);
	Waits.NoteSent(0.6, true);
	Waits.BeginPass(11.0);
	const FRTSNetWaitWindow::FStretch First = Waits.GetLast();
	TestTrue(TEXT("first stretch: counts"), First.NumSent == 4 && First.NumSentWhenShort == 3 && First.NumLeftUnsent == 2);
	TestTrue(TEXT("first stretch: waits"),
	         FMath::IsNearlyEqual(First.WaitSumSeconds, 1.1) && First.MaxWaitSeconds == 0.6
	         && First.MinWaitWhenShortSeconds == 0.2 && First.MaxUnsentSeconds == 0.4);
	Waits.NoteSent(0.05, false);
	Waits.BeginPass(12.0);
	TestTrue(TEXT("second stretch holds only its own"),
	         Waits.GetLast().NumSent == 1 && Waits.GetLast().MaxWaitSeconds == 0.05 && Waits.GetLast().NumSentWhenShort == 0);
	TestTrue(TEXT("the longest ever is kept"),
	         Waits.GetLongestWaitSeconds() == 0.6 && Waits.GetLongestUnsentSeconds() == 0.4);
	TestEqual(TEXT("stretches over"), static_cast<int32>(Waits.GetNumStretchesClosed()), 2);
	// A clock that went back closes the stretch instead of keeping it open for good.
	Waits.BeginPass(5.0);
	TestEqual(TEXT("stretches over after the clock went back"), static_cast<int32>(Waits.GetNumStretchesClosed()), 3);

	// Cost: a second of 100 frames costing 1 to 100 microseconds, then the frame that closes it.
	FRTSNetCostWindow Cost;
	for (int32 Frame = 0; Frame < 100; ++Frame)
	{
		Cost.Add(20.0 + 0.01 * Frame, 1.0e-6 * (((Frame * 37) % 100) + 1));
	}
	TestEqual(TEXT("cost: no stretch is over yet"), static_cast<int32>(Cost.GetNumStretchesClosed()), 0);
	Cost.Add(21.0, 5.0e-6);
	const FRTSNetCostWindow::FStretch Stretch = Cost.GetLast();
	TestEqual(TEXT("cost: frames of the stretch"), Stretch.NumSamples, 100);
	TestTrue(TEXT("cost: mean of 1 to 100 microseconds"), FMath::IsNearlyEqual(Stretch.MeanSeconds, 50.5e-6, 1e-9));
	TestTrue(TEXT("cost: 95th percentile"), FMath::IsNearlyEqual(Stretch.Percentile95Seconds, 95.0e-6, 1e-9));
	TestTrue(TEXT("cost: longest"), FMath::IsNearlyEqual(Stretch.MaxSeconds, 100.0e-6, 1e-9));
	TestTrue(TEXT("cost: totals since the start"),
	         Cost.GetNumTotal() == 101 && FMath::IsNearlyEqual(Cost.GetTotalSeconds(), 5050.0e-6 + 5.0e-6, 1e-9)
	         && FMath::IsNearlyEqual(Cost.GetLongestSeconds(), 100.0e-6, 1e-12));
	// More frames in a stretch than samples are held: the mean and the longest still count every frame.
	FRTSNetCostWindow Busy;
	for (int32 Frame = 0; Frame < 400; ++Frame)
	{
		Busy.Add(30.0 + 0.002 * Frame, Frame == 399 ? 1.0e-3 : 1.0e-6);
	}
	Busy.Add(31.0, 0.0);
	TestTrue(TEXT("cost: a stretch of 400 frames"),
	         Busy.GetLast().NumSamples == 400 && FMath::IsNearlyEqual(Busy.GetLast().MaxSeconds, 1.0e-3, 1e-12)
	         && FMath::IsNearlyEqual(Busy.GetLast().MeanSeconds, (399.0e-6 + 1.0e-3) / 400.0, 1e-12));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRenderDelayBurstTest, "RTS.Net.State.RenderDelay.StallBurst",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRenderDelayBurstTest::RunTest(const FString& Parameters)
{
	for (const int32 Rate : {150, 300})
	{
		FRTSNetRenderDelayRule Rule;
		constexpr double Stall = 0.3;
		constexpr double Window = FRTSNetRenderDelayRule::WindowSeconds;
		const int32 BurstSize = FMath::RoundToInt32(Rate * Stall);
		const int32 WindowSize = FMath::RoundToInt32(Rate * Window);
		for (int32 Index = 0; Index < WindowSize - BurstSize; ++Index)
		{
			Rule.AddSample(static_cast<double>(Index) / Rate, 0.0);
		}
		for (int32 Index = 0; Index < BurstSize; ++Index)
		{
			Rule.AddSample(Window, Stall);
		}
		TestTrue(TEXT("the burst raises the delay"), Rule.Update(Window));
		int32 Changes = 0;
		double FirstChange = 0.0;
		for (int32 Index = 1; Index <= 2 * WindowSize; ++Index)
		{
			const double Elapsed = static_cast<double>(Index) / Rate;
			Rule.AddSample(Window + Elapsed, 0.0);
			if (Rule.Update(Window + Elapsed))
			{
				++Changes;
				FirstChange = Elapsed;
			}
		}
		TestEqual(TEXT("one fall without oscillation"), Changes, 1);
		TestTrue(TEXT("no early fall"), FirstChange >= Window && FirstChange <= Window + 0.55);
		TestEqual(TEXT("back to clean"), Rule.GetWantedDelaySeconds(), Rule.MinDelaySeconds);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRenderDelayFramesTest, "RTS.Net.State.RenderDelay.FrameExcess",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRenderDelayFramesTest::RunTest(const FString& Parameters)
{
	for (const int32 Fps : {20, 30})
	{
		FRTSNetRenderDelayRule Rule;
		constexpr double Hitch = 0.7;
		constexpr double Jitter = 0.12;
		double Now = 0.0;
		for (int32 Frame = 0; Frame < Fps; ++Frame)
		{
			Now += 1.0 / Fps;
			Rule.NoteFrame(Now);
			Rule.Update(Now);
		}
		Now += Hitch;
		for (int32 Batch = 0; Batch < 100; ++Batch)
		{
			Rule.AddSampleOfFrame(Now, Hitch - Batch * Hitch / 100);
		}
		Rule.NoteFrame(Now);
		TestFalse(TEXT("queued packets during a hitch do not raise delay"), Rule.Update(Now));
		for (int32 Frame = 0; Frame < 7 * Fps; ++Frame)
		{
			Now += 1.0 / Fps;
			Rule.AddSampleOfFrame(Now, Frame % 10 == 0 ? Jitter : 0.0);
			Rule.NoteFrame(Now);
			Rule.Update(Now);
		}
		TestTrue(TEXT("normal frames keep the full p95"), FMath::IsNearlyEqual(Rule.GetWantedDelaySeconds(), 0.17));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHostClockHighRateTest, "RTS.Net.State.HostClock.HighRate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHostClockHighRateTest::RunTest(const FString& Parameters)
{
	FRTSHostClockEstimate Clock;
	constexpr int32 Rate = 150;
	constexpr double SlowerBy = 0.12;
	Clock.AddSample(0, 0.0, 0.0);
	for (int32 Batch = 1; Batch <= 2 * Rate; ++Batch)
	{
		const double Now = static_cast<double>(Batch) / Rate;
		Clock.AddSample(0, Now - SlowerBy, Now);
	}
	TestEqual(TEXT("fast packet still covers the full two seconds"), Clock.GetTargetOffset(), 0.0);
	Clock.AddSample(0, 2.06 - SlowerBy, 2.06);
	TestTrue(TEXT("old bucket expired"), FMath::IsNearlyEqual(Clock.GetTargetOffset(), -SlowerBy));
	return true;
}

#endif
