// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** How an aircraft of a map starts: on its wheels, or in the air at the height where its kind flies. */
namespace WorldBuilderAircraft
{
	/** @return How far its origin is above the ground at the start; 0 for a class that is no aircraft. */
	double GetHeightCm(const UClass& AircraftClass, bool bIsAirborne);
	/** Call between the deferred spawn and FinishSpawning: the aircraft reads this once. */
	void SetIsAirborne(AActor& Aircraft, bool bIsAirborne);
}
