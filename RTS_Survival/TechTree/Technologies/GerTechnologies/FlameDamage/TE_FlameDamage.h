// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_FlameDamage.generated.h"

class AInfantryWeaponMaster;
class ASquadController;
class ASquadUnit;
class ATankMaster;
class ACPPTurretsMaster;
class UHullWeaponComponent;
class UWeaponState;

/**
 * @brief Recolours flame weapon VFX on eligible researched units while preserving weapon behaviour.
 */
UCLASS()
class UTE_FlameDamage : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_FlameDamage();

protected:
	virtual void ApplyOnTank_Internal(ATankMaster* Tank) override;
	virtual void ApplyOnSquad_Internal(ASquadController* Squad) override;

public:
	void ApplyFlameColorToTankHullWeapons(ATankMaster& Tank) const;
	void ApplyFlameColorToInfantryWeapon(AInfantryWeaponMaster& InfantryWeapon) const;
	void ApplyFlameColorToTurret(ACPPTurretsMaster& Turret) const;

private:
	void ApplyFlameColorToTankTurrets(ATankMaster& Tank) const;
	void ApplyFlameColorToSquadUnit(ASquadUnit& SquadUnit) const;
	bool ApplyFlameColorToWeapons(const TArray<UWeaponState*>& Weapons) const;

	UPROPERTY(EditDefaultsOnly, Category = "Technology|Flame Damage")
	FLinearColor M_FlameColor;
};
