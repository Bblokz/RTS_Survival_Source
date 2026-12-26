// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The movement of the small hoist that lifts crates with vehicle parts from the pad beside the hall into their store. Only for
 * the eye: scavengers bring in vehicle parts without a vehicle that could be unloaded, so they are stored before it moves.
 */
struct FShieldRailPartsHoist
{
	struct FPose
	{
		// Along the beam, in the axes of the HQ.
		double AlongSide = 0.0;
		// From the beam to the top of the grab.
		double Drop = 0.0;
		bool bCarriesCrate = false;
	};

	/** @brief Another crate came in; a few wait at most. */
	void AddCrate();
	void Tick(double Seconds);
	FPose GetPose() const;
	/** @return Whether a crate waits on the pad. */
	bool GetIsCrateOnPad() const;
	bool GetIsBusy() const { return M_CrateCount > 0; }

	static double GetCycleSeconds();

private:
	int32 M_CrateCount = 0;
	double M_CycleSeconds = 0.0;
};
