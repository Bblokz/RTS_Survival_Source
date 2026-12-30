// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * Distance to the surface of a target instead of to its middle. A weapon that has to touch needs it: the middle of a tank
 * lies metres inside its hull and that of a house even further.
 */
namespace PDReach
{
	/** @return The nearest soldier when the target is a whole squad, which has no body itself; else the target. */
	const AActor& FindNearestBody(const AActor& Target, const FVector& From);

	/**
	 * @brief Tells how far away a target is, and where to strike it. These are two answers: OutSurface is not always the
	 * nearest spot, so never measure the distance to it.
	 * @param Target Soldier, squad, vehicle or building.
	 * @param From Where the attacker stands.
	 * @param Channel Only parts that block this trace channel count.
	 * @param OutSurface [out] Where to strike: a place on the body that a line from here really hits, found towards the
	 * middle of the target. The nearest spot can be the tip of a mudguard, beside which a big mouth bites air.
	 * @return Distance in cm to the nearest spot of the target, wherever that is; 0 inside the target.
	 */
	float FindNearestSurface(const AActor& Target, const FVector& From, ECollisionChannel Channel, FVector& OutSurface);
}
