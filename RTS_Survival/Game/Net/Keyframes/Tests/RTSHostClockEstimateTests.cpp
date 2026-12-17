// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSHostClockEstimate: the estimate under constant, jittered and stepping travel times, and that the
// host and render time it answers never run backwards.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSHostClockTestHarness.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockConstantLatencyTest, "RTS.Net.Keyframes.HostClock.ConstantLatency",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockConstantLatencyTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	constexpr double TravelSeconds = 0.06;
	FClockHarness Harness;
	TestFalse(TEXT("A clock without samples says so"), Harness.Clock.GetHasSample());
	TestNear(*this, TEXT("A clock without samples answers zero"), Harness.Clock.GetRenderTime(LocalStartSeconds),
	         0.0, Tolerance);

	Harness.Run(5.0, TravelSeconds, 0.0);
	TestTrue(TEXT("The clock has samples after packets arrived"), Harness.Clock.GetHasSample());
	// The estimate is the host time of the newest data that can have arrived: the host clock minus the travel.
	TestNear(*this, TEXT("The estimate lags the host clock by the travel time from the first sample on"),
	         Harness.SmallestLag, TravelSeconds, Tolerance);
	TestNear(*this, TEXT("The estimate never lags more than the travel time"), Harness.LargestLag, TravelSeconds,
	         Tolerance);
	TestNear(*this, TEXT("The render time is the estimate minus the interpolation delay"),
	         Harness.LastHostTime - Harness.LastRenderTime, 0.1, Tolerance);
	TestNear(*this, TEXT("The estimate advances one frame per frame"), Harness.SmallestHostStep, FrameSeconds,
	         Tolerance);
	TestNear(*this, TEXT("The estimate never advances more than one frame per frame"), Harness.LargestHostStep,
	         FrameSeconds, Tolerance);
	TestNear(*this, TEXT("The applied offset is the true offset minus the travel time"),
	         Harness.Clock.GetAppliedOffset(), TrueOffsetSeconds - TravelSeconds, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockJitterTest, "RTS.Net.Keyframes.HostClock.JitteredSamples",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockJitterTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	constexpr double BaseTravelSeconds = 0.05;
	constexpr double JitterSeconds = 0.04;
	// The fastest packet of the last two seconds is close to the base travel time; this much is allowed on top.
	constexpr double SettledSlackSeconds = 0.012;
	FClockHarness Harness;
	const double SlewRate = Harness.Clock.GetSettings().MaxSlewRate;

	Harness.Run(5.0, BaseTravelSeconds, JitterSeconds);
	TestTrue(TEXT("The estimate is never ahead of the fastest possible packet"),
	         Harness.SmallestLag >= BaseTravelSeconds - Tolerance);
	TestAtMost(*this, TEXT("The estimate never lags more than the slowest packet"), Harness.LargestLag,
	           BaseTravelSeconds + JitterSeconds + Tolerance);

	Harness.ResetStats();
	Harness.Run(30.0, BaseTravelSeconds, JitterSeconds);
	TestTrue(TEXT("Settled: the estimate is never ahead of the fastest possible packet"),
	         Harness.SmallestLag >= BaseTravelSeconds - Tolerance);
	TestAtMost(*this, TEXT("Settled: the estimate stays close to the fastest packet, not the average one"),
	           Harness.LargestLag, BaseTravelSeconds + SettledSlackSeconds);
	// Jitter moves the estimate only at the slew rate: no visible jump in what is drawn.
	TestTrue(TEXT("Under jitter the estimate keeps running forward"),
	         Harness.SmallestHostStep >= FrameSeconds * (1.0 - SlewRate) - Tolerance);
	TestAtMost(*this, TEXT("Under jitter the estimate never jumps ahead"), Harness.LargestHostStep,
	           FrameSeconds * (1.0 + SlewRate) + Tolerance);
	TestTrue(TEXT("Under jitter the render time keeps running forward"), Harness.SmallestRenderStep > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockLatencyStepTest, "RTS.Net.Keyframes.HostClock.LatencyStep",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockLatencyStepTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	constexpr double FastTravelSeconds = 0.05;
	constexpr double SlowTravelSeconds = 0.15;
	constexpr double SettledTolerance = 0.001;
	FClockHarness Harness;
	const double SlewRate = Harness.Clock.GetSettings().MaxSlewRate;
	Harness.Run(5.0, FastTravelSeconds, 0.0);
	TestNear(*this, TEXT("Settled on the fast route"), Harness.GetLag(), FastTravelSeconds, SettledTolerance);

	// The route becomes 100 ms slower. The fast samples leave the window, then the estimate slews after them.
	Harness.ResetStats();
	Harness.Run(10.0, SlowTravelSeconds, 0.0);
	TestNear(*this, TEXT("The estimate follows a route that became slower"), Harness.GetLag(), SlowTravelSeconds,
	         SettledTolerance);
	TestTrue(TEXT("While following a slower route the estimate keeps running forward"),
	         Harness.SmallestHostStep >= FrameSeconds * (1.0 - SlewRate) - Tolerance);
	TestAtMost(*this, TEXT("While following a slower route the estimate never jumps"), Harness.LargestHostStep,
	           FrameSeconds * (1.0 + SlewRate) + Tolerance);

	// The route becomes fast again: the first fast packet is the new best sample, the estimate slews towards it.
	Harness.ResetStats();
	Harness.Run(5.0, FastTravelSeconds, 0.0);
	TestNear(*this, TEXT("The estimate follows a route that became faster"), Harness.GetLag(), FastTravelSeconds,
	         SettledTolerance);
	TestAtMost(*this, TEXT("While following a faster route the estimate never jumps"), Harness.LargestHostStep,
	           FrameSeconds * (1.0 + SlewRate) + Tolerance);
	TestTrue(TEXT("While following a faster route the estimate keeps running forward"),
	         Harness.SmallestHostStep >= FrameSeconds - Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSHostClockMonotonicTest, "RTS.Net.Keyframes.HostClock.MonotonicRenderTime",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSHostClockMonotonicTest::RunTest(const FString& Parameters)
{
	using namespace RTSKeyframeTestHelpers;
	using namespace RTSHostClockTestHarness;
	constexpr double FastTravelSeconds = 0.05;
	// Above the snap threshold of 0.5 s: the estimate is taken over at once instead of followed slowly. Below
	// the backward jump limit of 1 s: still the same time base.
	constexpr double StalledTravelSeconds = 0.9;
	constexpr double SettledTolerance = 0.001;
	FClockHarness Harness;
	Harness.Run(3.0, FastTravelSeconds, 0.0);

	// A snap backwards: the answers never go back. They stand still for a bounded time, then run on slowly until
	// the estimate has caught up.
	Harness.ResetStats();
	Harness.Run(12.0, StalledTravelSeconds, 0.0);
	TestNear(*this, TEXT("After a snap the estimate is on the new travel time"), Harness.GetLag(),
	         StalledTravelSeconds, SettledTolerance);
	TestTrue(TEXT("A snap backwards never moves the host time back"), Harness.SmallestHostStep >= 0.0);
	TestTrue(TEXT("A snap backwards never moves the render time back"), Harness.SmallestRenderStep >= 0.0);
	TestNear(*this, TEXT("During a snap backwards the host time stands still"), Harness.SmallestHostStep, 0.0,
	         Tolerance);
	TestAtMost(*this, TEXT("The host time stands still no longer than the hold limit"), Harness.LongestStallSeconds,
	           Harness.Clock.GetSettings().MaxBackwardHoldSeconds + FrameSeconds + Tolerance);

	// A snap forwards is a jump ahead, which is allowed.
	Harness.Run(3.0, FastTravelSeconds, 0.0);
	TestNear(*this, TEXT("After a snap forwards the estimate is on the fast travel time"), Harness.GetLag(),
	         FastTravelSeconds, SettledTolerance);
	TestTrue(TEXT("A snap forwards is one large step"),
	         Harness.LargestHostStep > Harness.Clock.GetSettings().SnapThresholdSeconds);

	// Odd input: a local clock that steps back, samples that are not numbers, settings out of range.
	const double HostTimeBefore = Harness.Clock.GetHostTime(Harness.LocalNow);
	TestNear(*this, TEXT("A local clock that steps back gets the last answer"),
	         Harness.Clock.GetHostTime(Harness.LocalNow - 10.0), HostTimeBefore, Tolerance);
	TestNear(*this, TEXT("A local time that is not a number gets the last answer"),
	         Harness.Clock.GetHostTime(std::numeric_limits<double>::quiet_NaN()), HostTimeBefore, Tolerance);
	TestFalse(TEXT("A sample that is not a number is refused"),
	          Harness.Clock.AddSample(0, std::numeric_limits<double>::quiet_NaN(), Harness.LocalNow));
	Harness.Clock.SetInterpolationDelay(-1.0);
	TestNear(*this, TEXT("A negative delay is taken as none"),
	         Harness.Clock.GetSettings().InterpolationDelaySeconds, 0.0, Tolerance);
	FRTSHostClockSettings WildSettings;
	WildSettings.MaxSlewRate = 5.0;
	Harness.Clock.SetSettings(WildSettings);
	TestNear(*this, TEXT("The slew rate is capped so time keeps running forward"),
	         Harness.Clock.GetSettings().MaxSlewRate, FRTSHostClockEstimate::MaxAllowedSlewRate, Tolerance);

	Harness.Clock.Reset();
	TestFalse(TEXT("Reset forgets the samples"), Harness.Clock.GetHasSample());
	return true;
}

#endif
