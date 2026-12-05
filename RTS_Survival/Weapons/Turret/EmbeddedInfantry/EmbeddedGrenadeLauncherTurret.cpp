// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "EmbeddedGrenadeLauncherTurret.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace EmbeddedGrenadeLauncherTurretConstants
{
	// The muzzle socket of the rifle grenade launcher mesh (SM_Ger_InfantryWeapon_GrenadeRifle).
	const FName DefaultFireSocketName = TEXT("L_0");
	const FName DefaultWeaponName = TEXT("RoofGrenadeLauncher_30MM_Incendiary");
}

AEmbeddedGrenadeLauncherTurret::AEmbeddedGrenadeLauncherTurret()
{
	GrenadeWeapon.WeaponName = EmbeddedGrenadeLauncherTurretConstants::DefaultWeaponName;
	GrenadeWeapon.FireSocketName = EmbeddedGrenadeLauncherTurretConstants::DefaultFireSocketName;
	GrenadeWeapon.WeaponBurstMode = EWeaponFireMode::Single;
	GrenadeWeapon.ProjectileSystem = EProjectileNiagaraSystem::TankShell;
	// A close-defence gunner: infantry only, on his own, never on the host's attack orders.
	InfantryTurretSettings.bEngageInfantryOnly = true;
	InfantryTurretSettings.bIgnoreHostAttackOrders = true;
}

void AEmbeddedGrenadeLauncherTurret::BeginPlay()
{
	// The Blueprint BeginPlay (no weapon setup of its own) runs in Super.
	Super::BeginPlay();
	BeginPlay_SetupGrenadeWeapon();
}

void AEmbeddedGrenadeLauncherTurret::BeginPlay_SetupGrenadeWeapon()
{
	if (not IsValid(WeaponMesh))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "WeaponMesh", "BeginPlay_SetupGrenadeWeapon", this);
		return;
	}
	if (GetWeaponCount() > 0)
	{
		RTSFunctionLibrary::ReportError(GetName() + " already has a weapon at BeginPlay; its Blueprint must not set "
			"one up too. The grenade launcher is not added.");
		return;
	}
	FInitWeaponStateArchProjectile WeaponSetup = GrenadeWeapon;
	WeaponSetup.OwningPlayer = GetOwningPlayerForWeaponInit();
	WeaponSetup.WeaponOwner = this;
	WeaponSetup.MeshComponent = WeaponMesh;
	SetupPooledArchProjectileWeapon(WeaponSetup);
}
