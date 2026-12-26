// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * @brief Test runs without a graphics card: the fog of war needs Niagara, so nobody would see anybody. This tells every unit what
 * the fog would tell it, from the same sight radii.
 */
namespace WarsawSight
{
	/** @brief Every unit is seen when, and only when, an enemy has it within sight. Call it again and again. */
	void Update(UWorld& World);
}
