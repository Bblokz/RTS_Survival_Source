#pragma once

#include "CoreMinimal.h"

class ABuildingExpansion;

namespace SkirmishFuelRoute
{
	/** Finds a reachable loading bay and incoming route after construction finishes. */
	void Establish(ABuildingExpansion& Building, const FVector2D& BuildingHalfExtent);
}
