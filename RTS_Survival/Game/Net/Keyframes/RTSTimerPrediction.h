// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Progress of a timed step (training, construction, research, cooldown) as "started at, expected to end
 * at": sent once, read at any host time, replaced as a whole when the host changes rate, pauses or resumes.
 * A timer nobody set is paused at zero progress.
 */
struct FRTSTimerPrediction
{
	/**
	 * @brief A timer that runs from ProgressAtStart at StartTime to full at EndTime.
	 * @param StartTime Host seconds at which ProgressAtStart holds.
	 * @param EndTime Host seconds at which the step is expected to be done; at or before StartTime means done.
	 * @param ProgressAtStart 0..1, clamped.
	 */
	static FRTSTimerPrediction MakeRunning(double StartTime, double EndTime, float ProgressAtStart = 0.f);

	/**
	 * @brief A timer that stands still.
	 * @param PauseTime Host seconds at which it was paused.
	 * @param FrozenProgress 0..1, clamped; the progress at every moment while paused.
	 * @param RemainingSeconds Time the step still needs once it runs again at the rate it had.
	 */
	static FRTSTimerPrediction MakePaused(double PauseTime, float FrozenProgress, double RemainingSeconds);

	/** @return Progress 0..1 at a host time: the start value before the start, 1 from the end on. */
	float GetProgressAt(double TimeSeconds) const;
	/** @return Whether the step is done at a host time; never while paused. */
	bool GetIsFinishedAt(double TimeSeconds) const;
	/** @return Seconds left at a host time, not below zero; while paused the time left once it runs again. */
	double GetRemainingSecondsAt(double TimeSeconds) const;

	/**
	 * @brief Host side: the rate changed (a second builder, a bonus). Restarts the prediction at Now with the
	 * progress it has there, so the bar does not jump, and with the new end. A paused timer stays paused with
	 * its frozen progress; NewEndTime - Now becomes the time it needs once it runs again.
	 */
	void CorrectEndTime(double Now, double NewEndTime);
	/** Host side: freezes the progress it has at Now and remembers the time left. No effect while paused. */
	void Pause(double Now);
	/** Host side: runs on from Now with the time that was left at the pause. No effect while running. */
	void Resume(double Now);

	bool GetIsPaused() const { return bM_IsPaused; }
	double GetStartTime() const { return M_StartTime; }
	/** While paused: start time plus the time left. */
	double GetEndTime() const { return M_EndTime; }
	float GetProgressAtStart() const { return M_ProgressAtStart; }

private:
	// While paused: the moment of the pause.
	double M_StartTime = 0.0;
	double M_EndTime = 0.0;
	float M_ProgressAtStart = 0.f;
	bool bM_IsPaused = true;
};
