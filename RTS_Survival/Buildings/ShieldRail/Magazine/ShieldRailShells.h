// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "ShieldRailShells.generated.h"

/** @brief What the sunken magazine gives out. The order is that of its shafts, its buttons and its meshes. */
UENUM(BlueprintType)
enum class EShieldRailShellKind : uint8
{
	ArmourPiercing,
	HighExplosive,
	Radixite
};
