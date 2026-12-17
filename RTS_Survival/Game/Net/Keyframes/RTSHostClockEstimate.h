// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief Tuning of the client's host clock; the defaults suit a host tick of 10 to 30 Hz. */
struct FRTSHostClockSettings
{
	// How far behind the estimated host time the client draws: the buffer it interpolates in. A change is
	// taken over gradually, at DelaySlewRate.
	double InterpolationDelaySeconds = 0.1;
	// Seconds the estimate may gain or lose per local second while it follows the samples. Below 1, so the
	// estimated host time keeps running forward while it loses time.
	double MaxSlewRate = 0.05;
	// An error larger than this is not followed slowly but taken over at once.
	double SnapThresholdSeconds = 0.5;
	// Samples older than this many local seconds no longer count. Decides how long the estimate stays on a
	// route that became slower, whatever the packet rate.
	double SampleWindowSeconds = 2.0;
	// After the estimate was taken over backwards the answers may not go back. They stand still for at most
	// this long, then run on at CatchUpRate until the estimate has caught up with them.
	double MaxBackwardHoldSeconds = 0.25;
	// Fraction of real speed the answers run at while they are ahead of the estimate. 0..1.
	double CatchUpRate = 0.5;
	// Seconds the interpolation delay in use may change per local second.
	double DelaySlewRate = 0.1;
};

/**
 * @brief The client's estimate of the host's clock, from the host time stamps in received packets. Feed it
 * AddSample per stamped packet and ask GetRenderTime once per frame with the local clock; that is the moment to
 * evaluate timelines at. Reads no engine clock: every time is passed in.
 *
 * The stamp must be the host's WALL time since match start: real seconds that never pause, never scale with game
 * speed and never lose time in a hitch. Pause and game speed travel separately. A stamp that stops or jumps
 * makes the estimate wrong for seconds; where a jump cannot be avoided, call NotifyHostTimeDiscontinuity.
 */
struct FRTSHostClockEstimate
{
	// Most samples held. More stamped packets than this within the sample window shorten the window.
	static constexpr int32 MaxSamples = 64;
	static constexpr double MaxAllowedSlewRate = 0.5;

	void SetSettings(const FRTSHostClockSettings& Settings);
	const FRTSHostClockSettings& GetSettings() const { return M_Settings; }
	/** Negative or not finite is taken as zero. The delay in use moves there at the delay slew rate. */
	void SetInterpolationDelay(double DelaySeconds);

	/**
	 * @brief One packet: the host wall time written into it and the local time it arrived.
	 * @return False when a time is not finite; the sample is left out then.
	 */
	bool AddSample(double HostTimeStamp, double LocalReceiveTime);

	/**
	 * @brief The host's time stamps made a small jump the host knows about. Forgets the samples; the next sample
	 * is taken over at once instead of followed slowly. The answers still never go back. For a new time base
	 * (a new match) use Reset and reset the timelines with it.
	 */
	void NotifyHostTimeDiscontinuity();

	/**
	 * @brief Estimated host time at a local time: the host time of the newest data that can have arrived by then
	 * (host clock minus the shortest travel time seen lately). Never lower than an earlier answer.
	 * @return Zero before the first sample.
	 */
	double GetHostTime(double LocalNow);

	/**
	 * @brief The host time to draw at: GetHostTime minus the interpolation delay in use. Never lower than an
	 * earlier answer.
	 * @return Zero before the first sample.
	 */
	double GetRenderTime(double LocalNow);

	/** @return Whether a sample arrived since construction or Reset. */
	bool GetHasSample() const { return bM_HasEverSampled; }
	/** @return Host minus local clock the estimate moves towards: the largest offset among the samples held. */
	double GetTargetOffset() const { return M_TargetOffset; }
	/** @return Host minus local clock the answers are built from; follows the target at the slew rate. */
	double GetAppliedOffset() const { return M_AppliedOffset; }
	/** @return The interpolation delay the render time uses now, on its way to the one in the settings. */
	double GetAppliedInterpolationDelay() const { return M_AppliedDelay; }
	int32 GetNumSamples() const { return M_NumSamples; }

	/** Forgets every sample and answer; the settings stay. Answers after it may be lower than before it. */
	void Reset();

private:
	void AdvanceTo(double LocalNow);
	void AdvanceHostTime(double LocalNow, double DeltaSeconds);
	/** Drops the samples that left the window, always keeping the newest, and takes the largest that is left. */
	void ExpireSamplesAndRetarget(double LocalNow);
	void PushSample(double Offset, double LocalReceiveTime);

	FRTSHostClockSettings M_Settings;
	// Host stamp minus local receive time per packet, and when it arrived; a ring whose oldest entry is at
	// M_FirstSample.
	double M_SampleOffsets[MaxSamples] = {};
	double M_SampleLocalTimes[MaxSamples] = {};
	int32 M_FirstSample = 0;
	int32 M_NumSamples = 0;
	double M_TargetOffset = 0.0;
	double M_AppliedOffset = 0.0;
	// The interpolation delay in use; follows the one in the settings at the delay slew rate.
	double M_AppliedDelay = FRTSHostClockSettings().InterpolationDelaySeconds;
	double M_LastLocalTime = 0.0;
	double M_LastHostTime = 0.0;
	double M_LastRenderTime = 0.0;
	// How long the host time has stood still in the current stretch of being ahead of the estimate.
	double M_HeldSeconds = 0.0;
	bool bM_HasEverSampled = false;
	// Whether M_LastLocalTime and M_LastHostTime hold an answer already.
	bool bM_HasAdvanced = false;
	bool bM_HasRenderTime = false;
	// The next sample is taken over at once.
	bool bM_SeedFromNextSample = false;
};
