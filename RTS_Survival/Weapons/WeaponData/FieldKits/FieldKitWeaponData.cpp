// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldKitWeaponData.h"

#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/RifleGrenade/RifleGrenadeBalance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace FieldKitWeaponsPrivate
{
	// Roof Grenade Launcher: a 30 mm rifle grenade instead of the 234/3's 5 cm flame charge.
	constexpr float GrenadeCalibre = 30.f;
	constexpr float FlameChargeCalibre = 50.f;
	// Share of the flame charge's blast (damage, TNT, shrapnel damage and count) a small rifle grenade keeps.
	constexpr float GrenadeBlastFraction = 0.35f;
	// Two grenades a clip, a short pause between them, then a reload.
	constexpr int32 GrenadeMagCapacity = 2;
	constexpr float GrenadeCooldownSeconds = 1.5f;
	constexpr float GrenadeReloadSeconds = 6.f;
	// Arch weapons scatter (100 - Accuracy) * ArchProjectileAccuracyMlt (8 cm) per axis: the flame charge's 10 is
	// +-7.2 m, which misses most targets at 10 m; 85 is +-1.2 m, inside the ground fire radius.
	constexpr int32 GrenadeAccuracy = 85;
	// A small burning patch that is out before the next clip, so one gunner keeps at most two fires in the shared pool.
	constexpr float GroundFireRadiusCm = 180.f;
	constexpr float GroundFireDurationSeconds = 4.f;
	constexpr float GroundFireDamagePerSecond = 12.f;
	constexpr float GroundFireVfxScale = 0.8f;

	void ScaleGrenadeBlast(FWeaponData& GrenadeData)
	{
		const float CalibreFraction = GrenadeCalibre / FlameChargeCalibre;
		GrenadeData.WeaponCalibre = GrenadeCalibre;
		GrenadeData.BaseDamage *= GrenadeBlastFraction;
		GrenadeData.TNTExplosiveGrams *= GrenadeBlastFraction;
		GrenadeData.ShrapnelDamage *= GrenadeBlastFraction;
		GrenadeData.ShrapnelParticles = FMath::Max(1, FMath::RoundToInt(
			                                           GrenadeData.ShrapnelParticles * GrenadeBlastFraction));
		GrenadeData.ShrapnelRange *= CalibreFraction;
		GrenadeData.ShrapnelPen *= CalibreFraction;
		GrenadeData.ArmorPen *= CalibreFraction;
		GrenadeData.ArmorPenMaxRange = GrenadeData.ArmorPen;
	}

	void SetGrenadeGroundFire(FRTSGroundFireSettings& GroundFire)
	{
		// Keeps the flame charge's armour falloff (infantry and soft vehicles burn, tanks do not).
		GroundFire.RadiusCm = GroundFireRadiusCm;
		GroundFire.DurationSeconds = GroundFireDurationSeconds;
		GroundFire.DamagePerSecond = GroundFireDamagePerSecond;
		GroundFire.VfxScale = GroundFireVfxScale;
	}

	// Roof Grenade Launcher field kit: the 234/3 flame charge (HE that leaves burning ground) shrunk to a rifle grenade.
	void AddRoofGrenadeLauncher(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		const FWeaponData* const FlameChargeData = WeaponDataMap.Find(EWeaponName::FlameCharge_50MM_234);
		if (not FlameChargeData)
		{
			RTSFunctionLibrary::ReportError("FieldKitWeapons: FlameCharge_50MM_234 missing, "
				"RoofGrenadeLauncher_30MM_Incendiary not added.");
			return;
		}
		FWeaponData GrenadeData = *FlameChargeData;
		GrenadeData.WeaponName = EWeaponName::RoofGrenadeLauncher_30MM_Incendiary;
		ScaleGrenadeBlast(GrenadeData);
		GrenadeData.Range = FieldKitWeapons::RoofGrenadeLauncherRange;
		GrenadeData.MagCapacity = GrenadeMagCapacity;
		GrenadeData.BaseCooldown = GrenadeCooldownSeconds;
		GrenadeData.ReloadSpeed = GrenadeReloadSeconds;
		GrenadeData.Accuracy = GrenadeAccuracy;
		SetGrenadeGroundFire(GrenadeData.GroundFire);
		WeaponDataMap.Add(EWeaponName::RoofGrenadeLauncher_30MM_Incendiary, GrenadeData);
	}

	// Rifle-Grenade Gunner: one Schiessbecher grenade per shot, then he reloads the cup. TUNABLE placeholders.
	constexpr int32 RifleGrenadeMagCapacity = 1;
	constexpr float RifleGrenadeReloadSeconds = 4.f;
	// A longer lob than the roof launcher's 10 m, so it scatters a little more (+-1.6 m per axis).
	constexpr int32 RifleGrenadeAccuracy = 80;
	// Projectile splash (AProjectile::HandleAoe) only runs from 45 mm up; the 30 mm roof launcher hurts by direct hits
	// and its burning ground. The Sprenggranate must burst on its own, so it counts as the 46 mm grenade body.
	constexpr float RifleGrenadeSplashCalibre = 46.f;
	// The squad volley's anti-personnel grenade (RifleGrenadeBalance), divided by the HE shell multipliers that
	// GLOBAL_GetWeaponDataForShellType applies when firing, so the fired shot carries the volley's numbers.
	namespace HEShell = DeveloperSettings::GameBalance::Weapons::Projectiles;
	constexpr float RifleGrenadeDirectHitDamage = RifleGrenadeBalance::AntiPersonnelDamage / HEShell::HE_DamageMlt;
	constexpr float RifleGrenadeSplashRadiusCm = RifleGrenadeBalance::AntiPersonnelRadius / HEShell::HE_ShrapnelRangeMlt;
	constexpr float RifleGrenadeSplashDamage = RifleGrenadeBalance::AntiPersonnelDamage / HEShell::HE_ShrapnelDamageMlt;
	constexpr float RifleGrenadeSplashPen = RifleGrenadeBalance::AntiPersonnelArmorPen / HEShell::HE_ShrapnelPenMlt;
	constexpr float RifleGrenadeArmorPen = RifleGrenadeBalance::AntiPersonnelArmorPen / HEShell::HE_ArmorPenMlt;
	constexpr int32 RifleGrenadeSplashParticles = 12;

	// Rifle-Grenade Gunner field kit: the roof launcher's 30 mm blast with the burning ground removed, at 20 m.
	void AddRifleGrenadeGunner(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		const FWeaponData* const RoofGrenadeData = WeaponDataMap.Find(EWeaponName::RoofGrenadeLauncher_30MM_Incendiary);
		if (not RoofGrenadeData)
		{
			RTSFunctionLibrary::ReportError("FieldKitWeapons: RoofGrenadeLauncher_30MM_Incendiary missing, "
				"RifleGrenadeGunner_30MM not added.");
			return;
		}
		FWeaponData GrenadeData = *RoofGrenadeData;
		GrenadeData.WeaponName = EWeaponName::RifleGrenadeGunner_30MM;
		GrenadeData.Range = FieldKitWeapons::RifleGrenadeGunnerRange;
		GrenadeData.MagCapacity = RifleGrenadeMagCapacity;
		GrenadeData.ReloadSpeed = RifleGrenadeReloadSeconds;
		GrenadeData.Accuracy = RifleGrenadeAccuracy;
		GrenadeData.WeaponCalibre = RifleGrenadeSplashCalibre;
		GrenadeData.BaseDamage = RifleGrenadeDirectHitDamage;
		GrenadeData.ArmorPen = RifleGrenadeArmorPen;
		GrenadeData.ArmorPenMaxRange = RifleGrenadeArmorPen;
		GrenadeData.ShrapnelRange = RifleGrenadeSplashRadiusCm;
		GrenadeData.ShrapnelDamage = RifleGrenadeSplashDamage;
		GrenadeData.ShrapnelPen = RifleGrenadeSplashPen;
		GrenadeData.ShrapnelParticles = RifleGrenadeSplashParticles;
		// A radius of 0 disables the ground fire: the Sprenggranate only bursts.
		GrenadeData.GroundFire = FRTSGroundFireSettings();
		WeaponDataMap.Add(EWeaponName::RifleGrenadeGunner_30MM, GrenadeData);
	}
}

void FieldKitWeapons::AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
{
	FieldKitWeaponsPrivate::AddRoofGrenadeLauncher(WeaponDataMap);
	FieldKitWeaponsPrivate::AddRifleGrenadeGunner(WeaponDataMap);
}
