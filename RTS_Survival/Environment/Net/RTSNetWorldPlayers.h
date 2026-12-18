// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
struct FRTSNetEventPlayArgs;

namespace RTSNetWorldPlayers
{
	void PlayOneShot(const FRTSNetEventPlayArgs& Args);

	/** @brief Keep the pickup settings available if a runtime removal beats its private OneShot.
	 * @param Actor Copy being removed from the runtime table.
	 * @param Id Runtime identity before removal.
	 * @return True when the hidden copy owns its remaining lifetime.
	 */
	bool HoldRemovedPickup(AActor& Actor, uint32 Id);
}
