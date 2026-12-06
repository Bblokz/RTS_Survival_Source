// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "VehicleModuleTypes.h"

enum class ETankSubtype : uint8;

/**
 * Where each vehicle type keeps its transmission and fuel tanks. The shared plate table says what a plate can reach;
 * this table says which of those modules actually sit behind it on a given vehicle.
 */
namespace VehicleModuleMountLayouts
{
	/**
	 * @brief Single source for the per-vehicle module positions used by the tank Blueprints and tests.
	 * @param TankSubtype Vehicle type.
	 * @param OutLayout Transmission and fuel tank mounts; all Unspecified when the type has none.
	 * @return True if the subtype has a layout; trains and other vehicles without modules return false.
	 */
	bool TryGetMountLayout(ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout);
}
