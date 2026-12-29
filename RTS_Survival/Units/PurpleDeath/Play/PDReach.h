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
	/**
	 * @brief Finds the nearest place on what the weapon can hit.
	 * @param Target Soldier, vehicle or building.
	 * @param From Where the attacker stands.
	 * @param Channel Only parts that block this trace channel count.
	 * @param OutSurface [out] That place; From itself when it lies inside the target.
	 * @return Distance in cm, 0 inside the target.
	 */
	float FindNearestSurface(const AActor& Target, const FVector& From, ECollisionChannel Channel, FVector& OutSurface);
}
