// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttachWeaponAbilityTypes.generated.h"

UENUM(BlueprintType)
enum class EAttachWeaponAbilitySubType : uint8
{
	Pz38AttachedMortarDefault,
	KingTigerAttachedRocketBarrage,
	HarvestChargedShot
};
