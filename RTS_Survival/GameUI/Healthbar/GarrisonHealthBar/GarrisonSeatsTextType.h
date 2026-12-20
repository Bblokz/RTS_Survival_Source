#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectMacros.h"

UENUM(Blueprintable, BlueprintType)
enum class EGarrisonSeatsTextType : uint8
{
	Seats,
	Units,
	DisplayFullSquads
};
