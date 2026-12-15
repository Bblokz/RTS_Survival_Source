// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourWeapon/BehaviourWeapon.h"
#include "BehaviourWeaponMGTowerRange.generated.h"

/**
 * @brief The MG tower's field-mount MG 42s fire from 8 m up and reach three times as far. Listed in the tower
 * blueprint's BehavioursWhenBuilt, so ABuildingExpansion adds it when the tower finishes building.
 */
UCLASS()
class RTS_SURVIVAL_API UBehaviourWeaponMGTowerRange : public UBehaviourWeapon
{
	GENERATED_BODY()

public:
	UBehaviourWeaponMGTowerRange();
};
