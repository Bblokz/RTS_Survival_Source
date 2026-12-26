// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

/**
 * Unit variant batch 4 weapon data (Wespe, Pz III M, Hetzer, JagdPanther, Jaguar Flanker), registered by ACPPGameState after batch 3
 * so the clones can copy their source entries. All numbers are TUNABLE (the user's balance call); stored values are
 * before the shell multipliers that GLOBAL_GetWeaponDataForShellType applies when firing.
 */
namespace VariantBatchFourWeapons
{
	// Wespe Radixite Howitzer: the fired radixite shell hits this many times as hard as the base Wespe's fired HE.
	constexpr float RadixiteHowitzerDamageInBaseShells = 1.5f;
	constexpr float RadixiteHowitzerCalibre = 200.f;
	constexpr float RadixiteHowitzerDotTotalDamage = 60.f;
	constexpr float RadixiteHowitzerDotDurationSeconds = 6.f;

	// Gamma Facility Radixite cannon: the Wespe Radixite Howitzer's shell at this fraction of its damage, and a shorter
	// reach (MediumArtilleryRange); the reload stays the howitzer's.
	constexpr float GammaCannonDamageInWespeShells = 0.6f;
	constexpr float GammaCannonCalibre = 150.f;
	constexpr float GammaCannonTntGrams = 400.f;

	// Pz III M Overcharged: one laser shot deals this many base Pz III M (KwK 39/1) shots, reload 4x the KwK 39/1's.
	// The damage is per beam iteration; the turret BP must use this many BeamIterations.
	constexpr int32 PzIIIMLaserBeamIterations = 1;
	constexpr float PzIIIMLaserDamageInKwK39Shots = 3.f;
	constexpr float PzIIIMLaserReloadSpeed = 10.f;

	// Hetzer Flame: the Flamm 15 with 33% less damage.
	constexpr float HetzerHullFlameDamage = 16.75f;

	// Hetzer Mortar (user H1 defaults) relative to the base 12 cm mortar.
	constexpr float HetzerMortarDamageMlt = 1.5f;
	constexpr float HetzerMortarTntMlt = 1.4f;
	constexpr float HetzerMortarReloadSpeed = 10.f;

	// JagdPanther Pfeil (J-P3 defaults).
	// Fired (after APCR x0.7) damage per shot; user 2026-10-27 (was 85 from calibre x1.15).
	constexpr float PfeilFiredDamagePerShot = 250.f;
	constexpr float PfeilReloadSpeed = 9.f;
	constexpr float PfeilArmorPen = 255.f;
	constexpr float PfeilArmorPenMaxRange = 250.f;
	constexpr float PfeilRangeMlt = 1.1f;
	constexpr int32 PfeilAccuracy = 97;

	// JagdPanther Bollwerk (J-B2 defaults).
	constexpr float BollwerkReloadSpeed = 16.f;
	constexpr int32 BollwerkAccuracy = 82;

	// Jaguar Flanker: two independent long 60mm guns, each its own weapon on this entry. Scaled from the Bison's long
	// 50mm by calibre (60 / 50); APCR only, one round per gun, the user's 9 s reload per gun.
	constexpr float FlankerCalibre = 60.f;
	constexpr float FlankerScaleFromBison = FlankerCalibre / 50.f;
	constexpr float FlankerReloadSpeed = 11.f;

	/** @param WeaponDataMap The player weapon map, already filled by the category initializers and batches 2-3. */
	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap);
}
