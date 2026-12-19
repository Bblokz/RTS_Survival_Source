#pragma once

#include "CoopEnemySources.h"

namespace CoopEnemy
{
	/**
	 * @brief Reject undeliverable shares before a mission depends on them.
	 * @param Kind Source transport and control mode.
	 * @param Recipe Immutable resolved units and effective capacities.
	 * @param Limit Initial team pressure for this difficulty and style.
	 * @return Empty for a legal recipe, otherwise a stable content error.
	 */
	FName Validate(ECoopSource Kind, const FCoopDispatch& Recipe, int32 Limit);
}
