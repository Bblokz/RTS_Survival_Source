// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSTimerPrediction.h"

namespace RTSTimerPredictionPrivate
{
	constexpr float FullProgress = 1.f;

	/** A value that is not a number counts as no progress. */
	float GetClampedProgress(const float Progress)
	{
		if (not FMath::IsFinite(Progress))
		{
			return 0.f;
		}
		return FMath::Clamp(Progress, 0.f, FullProgress);
	}
}

FRTSTimerPrediction FRTSTimerPrediction::MakeRunning(const double StartTime, const double EndTime,
                                                     const float ProgressAtStart)
{
	FRTSTimerPrediction Timer;
	Timer.M_StartTime = StartTime;
	Timer.M_EndTime = EndTime;
	Timer.M_ProgressAtStart = RTSTimerPredictionPrivate::GetClampedProgress(ProgressAtStart);
	Timer.bM_IsPaused = false;
	return Timer;
}

FRTSTimerPrediction FRTSTimerPrediction::MakePaused(const double PauseTime, const float FrozenProgress,
                                                    const double RemainingSeconds)
{
	FRTSTimerPrediction Timer;
	Timer.M_StartTime = PauseTime;
	Timer.M_EndTime = PauseTime + FMath::Max(RemainingSeconds, 0.0);
	Timer.M_ProgressAtStart = RTSTimerPredictionPrivate::GetClampedProgress(FrozenProgress);
	Timer.bM_IsPaused = true;
	return Timer;
}

float FRTSTimerPrediction::GetProgressAt(const double TimeSeconds) const
{
	if (bM_IsPaused)
	{
		return M_ProgressAtStart;
	}
	const double Duration = M_EndTime - M_StartTime;
	// Also catches a duration that is not a number.
	if (not (Duration > 0.0))
	{
		return TimeSeconds >= M_StartTime ? RTSTimerPredictionPrivate::FullProgress : M_ProgressAtStart;
	}
	if (not (TimeSeconds > M_StartTime))
	{
		return M_ProgressAtStart;
	}
	if (TimeSeconds >= M_EndTime)
	{
		return RTSTimerPredictionPrivate::FullProgress;
	}
	const double Alpha = (TimeSeconds - M_StartTime) / Duration;
	const double Progress = static_cast<double>(M_ProgressAtStart)
		+ (1.0 - static_cast<double>(M_ProgressAtStart)) * Alpha;
	return RTSTimerPredictionPrivate::GetClampedProgress(static_cast<float>(Progress));
}

bool FRTSTimerPrediction::GetIsFinishedAt(const double TimeSeconds) const
{
	if (bM_IsPaused)
	{
		return false;
	}
	return TimeSeconds >= M_EndTime && TimeSeconds >= M_StartTime;
}

double FRTSTimerPrediction::GetRemainingSecondsAt(const double TimeSeconds) const
{
	if (bM_IsPaused)
	{
		return FMath::Max(M_EndTime - M_StartTime, 0.0);
	}
	return FMath::Max(M_EndTime - FMath::Max(TimeSeconds, M_StartTime), 0.0);
}

void FRTSTimerPrediction::CorrectEndTime(const double Now, const double NewEndTime)
{
	if (bM_IsPaused)
	{
		// Still paused, with the frozen progress; only the time left once it runs again changes.
		M_EndTime = M_StartTime + FMath::Max(NewEndTime - Now, 0.0);
		return;
	}
	const float ProgressNow = GetProgressAt(Now);
	M_StartTime = Now;
	M_EndTime = NewEndTime;
	M_ProgressAtStart = ProgressNow;
	bM_IsPaused = false;
}

void FRTSTimerPrediction::Pause(const double Now)
{
	if (bM_IsPaused)
	{
		return;
	}
	const float ProgressNow = GetProgressAt(Now);
	const double RemainingSeconds = GetRemainingSecondsAt(Now);
	M_StartTime = Now;
	M_EndTime = Now + RemainingSeconds;
	M_ProgressAtStart = ProgressNow;
	bM_IsPaused = true;
}

void FRTSTimerPrediction::Resume(const double Now)
{
	if (not bM_IsPaused)
	{
		return;
	}
	const double RemainingSeconds = FMath::Max(M_EndTime - M_StartTime, 0.0);
	M_StartTime = Now;
	M_EndTime = Now + RemainingSeconds;
	bM_IsPaused = false;
}
