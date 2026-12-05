#pragma once


#include "CoreMinimal.h"

#include "RTSOutlineTypes.generated.h"

UENUM(BlueprintType)
enum class ERTSOutLineTypes : uint8
{
	None,
	Radixite,
	Metal,
	VehicleParts,
	// What a click in the sell mode would sell. The outline post process has three colour slots; this shares the
	// orange of VehicleParts (stencil 5), which matches the amber sell button.
	SellTarget
};