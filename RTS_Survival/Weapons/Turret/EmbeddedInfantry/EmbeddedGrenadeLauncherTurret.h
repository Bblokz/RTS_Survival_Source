// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "EmbeddedInfantryTurret.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "EmbeddedGrenadeLauncherTurret.generated.h"

/**
 * @brief An embedded infantry gunner whose weapon lobs arcing (pooled) projectiles, set up from class defaults instead
 * of an EventGraph Setup call: the Roof Grenade Launcher field kit's gunner (Puma, Sd.Kfz. 234/3). Mounted at runtime
 * by UEmbeddedTurretMountComponent like every embedded infantry turret.
 * @note Set GrenadeWeapon (weapon name, fire socket on WeaponMesh, VFX, arch settings) in the Blueprint class
 * defaults; owning player, weapon owner and mesh are filled in at BeginPlay.
 */
UCLASS()
class RTS_SURVIVAL_API AEmbeddedGrenadeLauncherTurret : public AEmbeddedInfantryTurret
{
	GENERATED_BODY()

public:
	AEmbeddedGrenadeLauncherTurret();

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grenade Launcher")
	FInitWeaponStateArchProjectile GrenadeWeapon;

private:
	void BeginPlay_SetupGrenadeWeapon();
};
