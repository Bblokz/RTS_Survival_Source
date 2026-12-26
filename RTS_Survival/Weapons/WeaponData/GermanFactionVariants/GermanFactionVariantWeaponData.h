// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

/**
 * Weapon data of the Strike and Breakthrough unit variants, registered by ACPPGameState after the field kits so the
 * clones can copy their source entries. All numbers are TUNABLE proposals from the variant plans. HE weapons store
 * their values before the HE multipliers that are applied when firing; fire shells and flames use the stored values.
 */
namespace GermanFactionVariantWeapons
{
	// Heavy rockets are weak against tanks: the fired HE penetration of the 32 cm rockets.
	constexpr float HeavyRocketFiredArmorPen = 20.f;
	constexpr float DrillingWarheadInRw61Shells = 0.4f;
	constexpr float HowitzerSdkfz251RangeMlt = 0.85f;
	constexpr float E25ReloadMltOfBollwerk = 1.25f;
	constexpr float FasswerferRangeMltOfMediumFlame = 1.6f;
	constexpr float LongRailRangeMlt = 1.1f;
	// Gives 3400: the shortest range of all siege guns.
	constexpr float FestungsbrecherRangeMltOfDirectSiege = 0.73f;
	constexpr float FestungsbrecherFiredArmorPen = 100.f;

	/** @param WeaponDataMap The player weapon map, already filled by the category initializers and earlier batches. */
	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap);
}
