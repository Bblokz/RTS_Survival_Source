// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "UnitQuickSelectTypes.generated.h"

/** The groups of units the quick select buttons and hotkeys (F1 to F4 by default) select map-wide. */
UENUM(BlueprintType)
enum class EUnitQuickSelect : uint8
{
	Scavengers,
	CombatUnits,
	IdleHarvesters,
	IdleNomadicTrucks,
	Count UMETA(Hidden)
};
