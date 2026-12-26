// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

/**
 * The heavy guns of the Soviet Shield rail base. The reload is the time after the ammunition car is back, see
 * UShieldRailAmmoComponent. The calibre, range class, reload and "strong damage" of the 180 mm come from the owner; all other
 * numbers are first values that the owner has not looked at yet.
 */
namespace ShieldRailWeapons
{
	constexpr float TurretGunCalibre = 180.f;
	// Of the 97 kg shell of the real B-1-P coast gun.
	constexpr float TurretGunTntGrams = 7800.f;
	// One round per barrel.
	constexpr int32 TurretGunRounds = 2;
	constexpr float TurretGunSecondsBetweenBarrels = 0.6f;
	constexpr float TurretGunReloadSeconds = 10.f;
	constexpr int32 TurretGunAccuracy = 32;

	// Six launchers with eight rockets each.
	constexpr int32 KatyushaRockets = 48;
	constexpr float KatyushaSecondsBetweenRockets = 0.22f;
	constexpr float KatyushaReloadSeconds = 35.f;

	// One basket, thrown at once: the turret fires them as one burst.
	constexpr int32 FireBarrels = 4;
	constexpr float FireBarrelReloadSeconds = 10.f;
	constexpr int32 FireBarrelAccuracy = 45;
	constexpr float FireBarrelRadiusCm = 650.f;
	constexpr float FireBarrelBurnSeconds = 14.f;
	constexpr float FireBarrelDamagePerSecond = 30.f;

	/** Runs after everything it copies, and before the artillery splash bonus and the global projectile speed. */
	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap);
}
