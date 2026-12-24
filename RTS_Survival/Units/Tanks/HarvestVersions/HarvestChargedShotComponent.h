// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/DamageType.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachedWeaponAbilityComponent.h"
#include "HarvestChargedShotComponent.generated.h"

class ACPPTurretsMaster;

/**
 * @brief Ability button of a tank whose turret stows a coil gun (turret property M_ChargedWeaponName).
 * Add it to the vehicle Blueprint and set its ability settings; it needs no graph setup.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UHarvestChargedShotComponent : public UAttachedWeaponAbilityComponent
{
	GENERATED_BODY()

public:
	virtual void ExecuteAttachedWeaponAbility(const FVector& TargetLocation) override;
	virtual float GetAttachedWeaponAbilityRange() const override;

private:
	ACPPTurretsMaster* FindChargedTurret() const;
};
