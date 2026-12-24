// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/**
 * @brief The one definition of an idle harvester and an idle nomadic truck of the local player, shared by the
 * idle unit buttons at the minimap and the quick select component. Units are added to what the array holds.
 */
namespace RTSIdleUnits
{
	void GatherIdleHarvesters(const UWorld* World, TArray<AActor*>& OutIdleUnits);
	/** Only packed trucks count: a nomadic vehicle that stands as a building is never idle here. */
	void GatherIdleNomadicTrucks(UWorld* World, TArray<AActor*>& OutIdleUnits);
}
