// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The Schiessbecher grenade's numbers, shared by everything that fires it: the squad volley (URifleGrenadeComponent),
 * the Rifle-Grenade Gunner kit's weapon (FieldKitWeaponData) and the vehicle volley card
 * (URifleGrenadeVolleyAimAbilityComponent). Owner's balance pass
 * pending: these are placeholders, see Docs/Units/FieldKit_RifleGrenadeVolley.md.
 */
namespace RifleGrenadeBalance
{
	// Gewehr-Sprenggranate: bursts where it lands and hurts infantry around it.
	constexpr float AntiPersonnelDamage = 60.f;
	constexpr float AntiPersonnelRadius = 320.f;
	// Like the airburst frag: enough to get through infantry armour, nothing against vehicles.
	constexpr float AntiPersonnelArmorPen = 15.f;

	// Gewehr-Panzergranate: fired at vehicles.
	constexpr float ShapedChargeDamage = 150.f;
	constexpr float ShapedChargeRadius = 120.f;
	constexpr float ShapedChargeFullArmorPen = 40.f;
	constexpr float ShapedChargeArmorPenFallOff = 5.f;
	constexpr float ShapedChargeMaxArmorPen = 70.f;

	// The rifle points this high in the firing pose; the grenade leaves along it.
	constexpr float LaunchPitchDegrees = 55.f;

	// The squad volley card and the vehicle volley card (URifleGrenadeVolleyAimAbilityComponent).
	constexpr float VolleyFireRange = 3200.f;
	constexpr float VolleyCooldownSeconds = 35.f;
	// Vehicle card: the one rifleman on the deck fires this many grenades, this far apart.
	constexpr int32 VehicleVolleyGrenades = 3;
	constexpr float VehicleVolleySecondsBetweenGrenades = 0.7f;
}

/** Assets of the Schiessbecher grenades, shared by the squad volley and the vehicle volley card. */
namespace RifleGrenadeAssets
{
	inline const TCHAR* const AntiPersonnelMeshPath =
		TEXT("/Game/RTS_Survival/Meshes/Weapons/Grenades/RifleGrenade/SM_Ger_GewehrSprengGranate"
			".SM_Ger_GewehrSprengGranate");
	inline const TCHAR* const ShapedChargeMeshPath =
		TEXT("/Game/RTS_Survival/Meshes/Weapons/Grenades/RifleGrenade/SM_Ger_GewehrPanzerGranate"
			".SM_Ger_GewehrPanzerGranate");
	inline const TCHAR* const ExplosionPath =
		TEXT("/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Medium/NS_Explosion_Medium_1"
			".NS_Explosion_Medium_1");
	inline const TCHAR* const ExplosionSoundPath =
		TEXT("/Game/RTS_Survival/Sounds/Explosions/Grenades/SmallGrenade/Cue_Grenade_small.Cue_Grenade_small");
	inline const TCHAR* const MuzzleFlashPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/VFX/NS_Single_MuzzleFlash.NS_Single_MuzzleFlash");
	inline const TCHAR* const LaunchSoundPath =
		TEXT("/Game/RTS_Survival/Sounds/WeaponSounds/Artillery/Mortars/MortarGrenadeWp/"
			"Cue_MortarGrenadeWeapon_Launch.Cue_MortarGrenadeWeapon_Launch");
	// Size of the anti-personnel burst relative to the shaped charge's.
	constexpr float AntiPersonnelEffectScale = 0.7f;
}
