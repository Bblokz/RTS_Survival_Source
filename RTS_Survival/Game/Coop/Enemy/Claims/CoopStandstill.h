#pragma once

#include "CoreMinimal.h"

/** @brief Finds attackers that stopped on their way. Needed because a unit that still holds an order never counts as idle. */
struct FCoopStandstill
{
	FVector Location = FVector::ZeroVector;
	int64 Since = -1;
	// When it came to a stop here. Orders restart the wait above but not this.
	int64 Stopped = -1;
	// How often it was sent on from this place.
	int32 Tries = 0;

	/**
	 * @param Here Where the unit is now.
	 * @param Now Match time in milliseconds.
	 * @param bBusy It fights, which counts as progress.
	 * @return Whether it has stood here for too long.
	 */
	bool Sample(const FVector& Here, int64 Now, bool bBusy);
	/** @brief Starts a new wait, so one order has time to work before the next. */
	void Sent(int64 Now);
	/** @return Whether the unit gave or took fire a moment ago. */
	static bool Fights(const AActor& Unit);
};
