// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/**
 * @brief How long the host of a co-op match holds back the objectives, the triggers and the forces with a time of their own.
 * The second PC has no way to say that its player has skipped the intro, so the host waits as long as the intro takes. Nobody
 * misses the start then, and a player who is gone holds up nothing. Knows no level, so that the tests can ask it.
 */
class FWorldBuilderCoopIntroClock
{
public:
	/**
	 * @param Seconds Of a clock that never stops.
	 * @param LengthSeconds What the intro takes, with the way back to the player's view.
	 */
	void Begin(double Seconds, float LengthSeconds);
	bool GetHasBegun() const { return M_EndSeconds.IsSet(); }
	/** @return Whether the intro is over on both PCs; false before it has begun. */
	bool GetIsOver(double Seconds) const;

private:
	// Unset before the intro begins.
	TOptional<double> M_EndSeconds;
};

/** Whether this PC shows the intro of a co-op match. Who comes when it has begun already does not get it any more. */
class FWorldBuilderCoopIntroReader
{
public:
	/**
	 * @brief Call it again and again.
	 * @param bIsFromHost Whether the host has written anything yet; before that nothing counts.
	 * @param bHasBegun What the host says about the intro.
	 * @return True once, when the intro begins.
	 */
	bool GetBeginsNow(bool bIsFromHost, bool bHasBegun);

private:
	bool bM_HasLooked = false;
	bool bM_HasBegun = false;
};
