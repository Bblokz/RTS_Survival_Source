// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * One throw of a creature that lobs pods out of a tube: it presses itself down while its sac pumps, the sac empties at
 * once, the tube snaps out and rings after. The body and the tube are two meshes that run the same throw.
 */
class RTS_SURVIVAL_API FPDLegsThrow
{
public:
	// The pod leaves the tube at this share of the throw.
	static constexpr double ReleaseShare = 0.62;

	/** @param Seconds The whole throw, from the first pump until the tube hangs still. */
	void Start(double Seconds);
	/** @return True in the one step in which the pod leaves. */
	bool Update(double Seconds);
	void Stop() { M_Seconds = 0.0; }
	bool GetIsActive() const { return M_Seconds > 0.0; }

	/** @return How far the body is pressed down, from 0 to 1; below 0 it is on its way up after the shot. */
	double GetPress() const;
	/** @return How far the sac is squeezed together: 0 at rest, 1 when it has emptied itself. */
	double GetSqueeze() const;
	/** @return Way of the mouth along the tube: -1 pulled in all the way, above 0 shot out. */
	double GetTravel() const;

private:
	double M_Seconds = 0.0;
	double M_Elapsed = 0.0;

	double GetShare() const { return M_Seconds > 0.0 ? M_Elapsed / M_Seconds : 0.0; }
	/** @return Seconds since the pod left, or below 0. */
	double GetSinceRelease() const { return M_Elapsed - ReleaseShare * M_Seconds; }
};
