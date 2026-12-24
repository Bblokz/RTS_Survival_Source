// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCurve.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTypes.h"

/**
 * The only place where the melt channels touch the rail code: both lay smooth lines of straights and arcs on the ground plan.
 * The channels use only the ground plan of a curve; their heights are in FForgeMeltKnot.
 */
using FForgeMeltCurve = FShieldRailCurve;
using FForgeMeltSegment = FShieldRailSegment;
using FForgeMeltObstacle = FShieldRailObstacle;
namespace ForgeMeltMath = ShieldRailMath;

namespace ForgeMeltCurve
{
	/**
	 * @brief Makes a drawn line into straights and arcs of at least the smallest radius.
	 * @param Points The line; at least two different points.
	 * @param StartYaw Direction in radians in which it has to leave its start; unset leaves it free.
	 * @param OutCurve The centre line, also when bends in it are too tight.
	 * @param OutTightParts Distances along the curve (from, to) where a bend is too tight.
	 * @return Whether there is a curve at all.
	 */
	bool MakeSmooth(
		const TArray<FVector2D>& Points, const TOptional<double>& StartYaw, FForgeMeltCurve& OutCurve,
		TArray<FVector2D>& OutTightParts);
}
