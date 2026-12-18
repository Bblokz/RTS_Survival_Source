// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSHostClockEstimate.h"

namespace RTSHostClockEstimatePrivate
{
	/** A value that is negative or not a number becomes zero. */
	double GetNonNegative(const double Value)
	{
		return Value > 0.0 ? Value : 0.0;
	}

	/** A value that is negative, infinite or not a number becomes zero. */
	double GetFiniteNonNegative(const double Value)
	{
		return FMath::IsFinite(Value) ? GetNonNegative(Value) : 0.0;
	}

	// Half of the 8-bit epoch range: an epoch less than this far ahead counts as newer.
	constexpr uint8 EpochHalfRange = 0x80;

	bool GetIsEpochNewer(const uint8 Epoch, const uint8 Than)
	{
		const uint8 Ahead = static_cast<uint8>(Epoch - Than);
		return Ahead != 0 && Ahead < EpochHalfRange;
	}
}

void FRTSHostClockEstimate::SetSettings(const FRTSHostClockSettings& Settings)
{
	using namespace RTSHostClockEstimatePrivate;
	M_Settings.InterpolationDelaySeconds = GetFiniteNonNegative(Settings.InterpolationDelaySeconds);
	M_Settings.MaxSlewRate = FMath::Min(GetNonNegative(Settings.MaxSlewRate), MaxAllowedSlewRate);
	M_Settings.SnapThresholdSeconds = GetNonNegative(Settings.SnapThresholdSeconds);
	M_Settings.SampleWindowSeconds = GetNonNegative(Settings.SampleWindowSeconds);
	M_Settings.MaxBackwardHoldSeconds = GetFiniteNonNegative(Settings.MaxBackwardHoldSeconds);
	M_Settings.CatchUpRate = FMath::Min(GetNonNegative(Settings.CatchUpRate), 1.0);
	// Capped like the clock slew: the render time must keep running forward while the delay grows.
	M_Settings.DelaySlewRate = FMath::Min(GetNonNegative(Settings.DelaySlewRate), MaxAllowedSlewRate);
	M_Settings.MaxBackwardJumpSeconds = GetFiniteNonNegative(Settings.MaxBackwardJumpSeconds);
	if (not bM_HasAdvanced)
	{
		M_AppliedDelay = M_Settings.InterpolationDelaySeconds;
	}
}

void FRTSHostClockEstimate::SetInterpolationDelay(const double DelaySeconds)
{
	FRTSHostClockSettings Settings = M_Settings;
	Settings.InterpolationDelaySeconds = DelaySeconds;
	SetSettings(Settings);
}

void FRTSHostClockEstimate::PushSample(const double Offset, const double LocalReceiveTime)
{
	// At the default window this is 50 ms. Expire by last arrival so a fast packet never ages out early.
	const double BucketSeconds = M_Settings.SampleWindowSeconds / (MaxSamples - 1);
	const double Age = LocalReceiveTime - M_CurrentBucketStart;
	if (M_NumSamples > 0 && Age >= 0.0 && Age < BucketSeconds)
	{
		const int32 Current = (M_FirstSample + M_NumSamples - 1) % MaxSamples;
		M_SampleOffsets[Current] = FMath::Max(M_SampleOffsets[Current], Offset);
		M_SampleLocalTimes[Current] = LocalReceiveTime;
		return;
	}
	M_CurrentBucketStart = LocalReceiveTime;
	if (M_NumSamples == MaxSamples)
	{
		M_FirstSample = (M_FirstSample + 1) % MaxSamples;
		--M_NumSamples;
	}
	const int32 Slot = (M_FirstSample + M_NumSamples) % MaxSamples;
	M_SampleOffsets[Slot] = Offset;
	M_SampleLocalTimes[Slot] = LocalReceiveTime;
	++M_NumSamples;
}

void FRTSHostClockEstimate::ExpireSamplesAndRetarget(const double LocalNow)
{
	const double OldestKeptTime = LocalNow - M_Settings.SampleWindowSeconds;
	while (M_NumSamples > 1 && M_SampleLocalTimes[M_FirstSample] < OldestKeptTime)
	{
		M_FirstSample = (M_FirstSample + 1) % MaxSamples;
		--M_NumSamples;
	}
	if (M_NumSamples == 0)
	{
		return;
	}
	// The packet that travelled fastest has the largest offset and is the least wrong: jitter only ever adds
	// travel time. Samples leave with the window, so a route that became slower is followed too.
	double LargestOffset = M_SampleOffsets[M_FirstSample];
	for (int32 Index = 1; Index < M_NumSamples; ++Index)
	{
		LargestOffset = FMath::Max(LargestOffset, M_SampleOffsets[(M_FirstSample + Index) % MaxSamples]);
	}
	M_TargetOffset = LargestOffset;
}

void FRTSHostClockEstimate::StartEpoch(const uint8 HostTimeEpoch)
{
	M_FirstSample = 0;
	M_NumSamples = 0;
	M_HostTimeEpoch = HostTimeEpoch;
	bM_HasEpoch = true;
	bM_SeedFromNextSample = true;
}

bool FRTSHostClockEstimate::AddSample(const uint8 HostTimeEpoch, const double HostTimeStamp,
                                      const double LocalReceiveTime)
{
	if (not FMath::IsFinite(HostTimeStamp) || not FMath::IsFinite(LocalReceiveTime))
	{
		return false;
	}
	if (bM_HasEpoch && HostTimeEpoch != M_HostTimeEpoch)
	{
		if (not RTSHostClockEstimatePrivate::GetIsEpochNewer(HostTimeEpoch, M_HostTimeEpoch))
		{
			return false;
		}
		StartEpoch(HostTimeEpoch);
	}
	M_HostTimeEpoch = HostTimeEpoch;
	bM_HasEpoch = true;
	// The stamp is as old as the packet's travel time, so a sample is the true offset minus that travel time.
	PushSample(HostTimeStamp - LocalReceiveTime, LocalReceiveTime);
	const double LocalNow = bM_HasAdvanced ? FMath::Max(LocalReceiveTime, M_LastLocalTime) : LocalReceiveTime;
	ExpireSamplesAndRetarget(LocalNow);
	// Until the first answer nothing was shown, so the best target so far is taken over without slewing.
	if (not bM_HasAdvanced || bM_SeedFromNextSample)
	{
		M_AppliedOffset = M_TargetOffset;
	}
	bM_SeedFromNextSample = false;
	bM_HasEverSampled = true;
	return true;
}

void FRTSHostClockEstimate::NotifyHostTimeDiscontinuity(const uint8 NewHostTimeEpoch)
{
	if (bM_HasEpoch && not RTSHostClockEstimatePrivate::GetIsEpochNewer(NewHostTimeEpoch, M_HostTimeEpoch))
	{
		return;
	}
	StartEpoch(NewHostTimeEpoch);
}

bool FRTSHostClockEstimate::ConsumeDidReset()
{
	const bool bDidReset = bM_DidReset;
	bM_DidReset = false;
	return bDidReset;
}

void FRTSHostClockEstimate::AdvanceHostTime(const double LocalNow, const double DeltaSeconds)
{
	const double EstimatedHostTime = LocalNow + M_AppliedOffset;
	if (EstimatedHostTime >= M_LastHostTime)
	{
		M_LastHostTime = EstimatedHostTime;
		M_HeldSeconds = 0.0;
		return;
	}
	const double SecondsAhead = M_LastHostTime - EstimatedHostTime;
	if (M_Settings.MaxBackwardJumpSeconds > 0.0 && SecondsAhead > M_Settings.MaxBackwardJumpSeconds)
	{
		// Further back than any change of the line can explain: the host's time base is a new one. Waiting for
		// it would freeze the picture for twice the jump, so the answers go back and the owner is told.
		M_LastHostTime = EstimatedHostTime;
		M_HeldSeconds = 0.0;
		M_AppliedDelay = M_Settings.InterpolationDelaySeconds;
		bM_HasRenderTime = false;
		bM_DidReset = true;
		return;
	}
	// The estimate was taken over backwards and the last answer is ahead of it. Never back: stand still for a
	// bounded time, then run on slowly until the estimate has caught up.
	const double HoldSeconds = FMath::Min(DeltaSeconds,
	                                      FMath::Max(M_Settings.MaxBackwardHoldSeconds - M_HeldSeconds, 0.0));
	M_HeldSeconds += HoldSeconds;
	const double SlowStep = (DeltaSeconds - HoldSeconds) * M_Settings.CatchUpRate;
	M_LastHostTime = FMath::Max(M_LastHostTime + SlowStep, EstimatedHostTime);
}

void FRTSHostClockEstimate::AdvanceTo(const double LocalNow)
{
	if (not bM_HasEverSampled || not FMath::IsFinite(LocalNow))
	{
		return;
	}
	if (not bM_HasAdvanced)
	{
		bM_HasAdvanced = true;
		M_LastLocalTime = LocalNow;
		M_LastHostTime = LocalNow + M_AppliedOffset;
		M_AppliedDelay = M_Settings.InterpolationDelaySeconds;
		return;
	}
	const double DeltaSeconds = LocalNow - M_LastLocalTime;
	if (DeltaSeconds <= 0.0)
	{
		return;
	}
	M_LastLocalTime = LocalNow;
	ExpireSamplesAndRetarget(LocalNow);
	const double OffsetError = M_TargetOffset - M_AppliedOffset;
	if (FMath::Abs(OffsetError) > M_Settings.SnapThresholdSeconds)
	{
		M_AppliedOffset = M_TargetOffset;
	}
	else
	{
		const double MaxStep = M_Settings.MaxSlewRate * DeltaSeconds;
		M_AppliedOffset += FMath::Clamp(OffsetError, -MaxStep, MaxStep);
	}
	AdvanceHostTime(LocalNow, DeltaSeconds);
	const double MaxDelayStep = M_Settings.DelaySlewRate * DeltaSeconds;
	M_AppliedDelay += FMath::Clamp(M_Settings.InterpolationDelaySeconds - M_AppliedDelay, -MaxDelayStep,
	                               MaxDelayStep);
}

double FRTSHostClockEstimate::GetHostTime(const double LocalNow)
{
	AdvanceTo(LocalNow);
	return M_LastHostTime;
}

double FRTSHostClockEstimate::GetRenderTime(const double LocalNow)
{
	AdvanceTo(LocalNow);
	if (not bM_HasAdvanced)
	{
		return 0.0;
	}
	const double RenderTime = M_LastHostTime - M_AppliedDelay;
	M_LastRenderTime = bM_HasRenderTime ? FMath::Max(M_LastRenderTime, RenderTime) : RenderTime;
	bM_HasRenderTime = true;
	return M_LastRenderTime;
}

void FRTSHostClockEstimate::Reset()
{
	M_FirstSample = 0;
	M_NumSamples = 0;
	M_TargetOffset = 0.0;
	M_AppliedOffset = 0.0;
	M_AppliedDelay = M_Settings.InterpolationDelaySeconds;
	M_LastLocalTime = 0.0;
	M_LastHostTime = 0.0;
	M_LastRenderTime = 0.0;
	M_HeldSeconds = 0.0;
	M_HostTimeEpoch = 0;
	bM_HasEpoch = false;
	bM_DidReset = false;
	bM_HasEverSampled = false;
	bM_HasAdvanced = false;
	bM_HasRenderTime = false;
	bM_SeedFromNextSample = false;
}
