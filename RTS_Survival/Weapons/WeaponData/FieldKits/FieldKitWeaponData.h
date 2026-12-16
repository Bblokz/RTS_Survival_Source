// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

/**
 * Weapons of the field modification kits (Docs/Units/FieldKit_*.md), registered by ACPPGameState after the variant
 * batches so the clones can copy their source entries. All numbers are TUNABLE (the owner's balance call); stored
 * values are before the shell multipliers that GLOBAL_GetWeaponDataForShellType applies when firing.
 */
namespace FieldKitWeapons
{
	// The Roof Grenade Launcher gunner only engages infantry this close (cm, from the gunner).
	constexpr float RoofGrenadeLauncherRange = 1000.f;
	// The Rifle-Grenade Gunner (StuG III, Marder, Panzerjager I, Wespe) lobs at infantry within this range (cm).
	constexpr float RifleGrenadeGunnerRange = 2000.f;

	/** @param WeaponDataMap The player weapon map, already filled by the category initializers and variant batches. */
	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap);
}
