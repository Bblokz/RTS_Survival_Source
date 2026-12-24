// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class ABuildingExpansion;

/**
 * @brief Blocks vehicles from a placed building expansion or field defence (URTSVehicleNavFootprintComponent on its
 * building mesh) from the moment it is placed; an expansion on a nomadic building keeps that building's training and
 * drop-off lanes open. ABuildingExpansion calls it on placement and whenever it swaps its mesh.
 */
namespace FBuildingExpansionNavFootprint
{
	void EnableOnPlacement(ABuildingExpansion& Expansion);

	// After the construction mesh and the built mesh swap: their collision differs.
	void RefreshAfterMeshChange(ABuildingExpansion& Expansion);

	// For an expansion with solid attached actors (the field workshop's welder cranes) that stick out past its building
	// mesh: vehicles that only avoid the mesh drive into those and get stuck on them.
	void IncludeAttachedActors(ABuildingExpansion& Expansion);
}
