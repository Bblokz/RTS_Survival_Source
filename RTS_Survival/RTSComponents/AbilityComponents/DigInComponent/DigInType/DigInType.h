#pragma once

#include "CoreMinimal.h"

#include "DigInType.generated.h"

UENUM(BlueprintType)
enum class EDigInType : uint8
{
	None,
	GerLightTankWall,
	GerMediumTankWall,
	GerHeavyTankWall,
	RusLightTankWall,
	RusMediumTankWall,
	RusHeavyTankWall,
	// Closed sandbag ring around a soft-skinned Soviet AA truck (GAZ-MM 72-K): front, sides and rear.
	RusAATruckRingWall,
	// Octagonal sandbag ring around a German flak half-track (SdKfz 7 Flak variants, SdKfz 9 37 mm).
	GerFlakTruckRingWall,
	// The SU-76 Zaslon's own folding armour screen; no sandbags.
	RusSu76Screen,
};
