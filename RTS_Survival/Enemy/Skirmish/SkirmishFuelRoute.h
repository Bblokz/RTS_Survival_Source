#pragma once

#include "CoreMinimal.h"

class ABuildingExpansion;

namespace SkirmishFuelRoute
{
	/**
	 * Finds a reachable loading bay and incoming route after construction finishes, beside the footprint (half extent
	 * around FootprintOffset in the building's frame) and away from the side its units leave by.
	 */
	void Establish(ABuildingExpansion& Building, const FVector2D& BuildingHalfExtent, const FVector2D& FootprintOffset = FVector2D::ZeroVector);
}
