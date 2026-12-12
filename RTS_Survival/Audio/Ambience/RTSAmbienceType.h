// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "RTSAmbienceType.generated.h"

/**
 * The kind of level a map is, picked on its mission manager; decides which ambience (looping bed + loose sounds)
 * plays for the whole mission. Each type gets its sounds from a URTSAmbienceDataAsset assigned in
 * Project Settings > Game > RTS Audio Settings > Ambience By Type. Add new types at the end.
 */
UENUM(BlueprintType)
enum class ERTSAmbienceType : uint8
{
	None UMETA(DisplayName="None (silent)"),
	Desert,
	Mountains,
	RuinedCity,
	Forest,
	Winter,
	Wetland,
	Industrial,
	Horror,
	// Glasshouse interiors (SK_Greenhouse): insects, a bird in the dome, far steam.
	Greenhouse,
};
