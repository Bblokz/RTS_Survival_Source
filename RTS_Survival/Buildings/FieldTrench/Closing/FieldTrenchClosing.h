// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"

/**
 * @brief Plans a trench that is joined at both ends: it follows the drag from its start port and leaves it where bends
 * and straights can land exactly on the end port. The kit only turns in steps of 15 degrees, so what is left over
 * is spread over the seams as kinks too small to see.
 * Pure geometry, and the same for the ghost the player sees and the host that checks a client's order.
 */
namespace FieldTrenchClosing
{
	/**
	 * @param DragPath From the start port to the end port.
	 * @param MaximumLengthCm The trench is never longer than this.
	 * @param Options Its start port and end port are both set.
	 * @return The pieces from the start port to the end port, without caps; empty when nothing fits between them.
	 */
	RTS_SURVIVAL_API TArray<FFieldTrenchPiecePlacement> PlanBetweenPorts(
		const TArray<FVector2D>& DragPath,
		float MaximumLengthCm,
		const FFieldTrenchPlanOptions& Options);
}
