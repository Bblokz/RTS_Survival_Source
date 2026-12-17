// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Decides when the host owes a client a batch for its clock stamp alone. The client's host clock wants at
 * least 5 stamped batches a second; a batch is due every interval, counted from when the last one was due, not
 * from when it went out, so a host whose frames are shorter than the interval sends the full rate whatever its
 * frame rate, and a host with longer frames sends one per frame.
 * Ask GetIsDue once per frame after everything else was sent, and tell NoteSent about every batch that goes out,
 * of any kind: each carries the stamp. Reads no clock: the time is passed in, in seconds of one monotonic clock.
 */
struct FRTSNetHeartbeatSchedule
{
	// About 15 a second: a host at 10 frames a second still sends 10, one at 5 still the 5 the clock needs.
	static constexpr double DefaultIntervalSeconds = 0.066;

	/** @param IntervalSeconds Not finite or not above zero: the default. */
	void SetInterval(const double IntervalSeconds)
	{
		const bool bIsUsable = FMath::IsFinite(IntervalSeconds) && IntervalSeconds > 0.0;
		M_IntervalSeconds = bIsUsable ? IntervalSeconds : DefaultIntervalSeconds;
	}

	double GetIntervalSeconds() const { return M_IntervalSeconds; }

	/** @return Whether a batch is owed now. True until the first batch went out. */
	bool GetIsDue(const double NowSeconds) const
	{
		return not bM_HasSent || NowSeconds >= M_NextDueSeconds;
	}

	/**
	 * @brief A batch went out now. One that was due moves the due time on by one interval, so time lost to a
	 * late frame is made up; when that is still not ahead of now, the schedule starts again from now instead
	 * of sending a burst. One that went out early (it carried other data) starts the interval again from now.
	 */
	void NoteSent(const double NowSeconds)
	{
		const bool bWasDue = bM_HasSent && NowSeconds >= M_NextDueSeconds;
		bM_HasSent = true;
		M_LastSentSeconds = NowSeconds;
		if (not bWasDue)
		{
			M_NextDueSeconds = NowSeconds + M_IntervalSeconds;
			return;
		}
		M_NextDueSeconds += M_IntervalSeconds;
		if (M_NextDueSeconds <= NowSeconds)
		{
			M_NextDueSeconds = NowSeconds + M_IntervalSeconds;
		}
	}

	bool GetHasSent() const { return bM_HasSent; }
	/** @return When the last batch went out; zero before the first. */
	double GetLastSentSeconds() const { return M_LastSentSeconds; }

private:
	double M_IntervalSeconds = DefaultIntervalSeconds;
	double M_NextDueSeconds = 0.0;
	double M_LastSentSeconds = 0.0;
	bool bM_HasSent = false;
};
