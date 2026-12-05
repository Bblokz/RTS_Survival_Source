// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldKitWeaponData.h"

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
}

void FieldKitWeapons::AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
{
	FieldKitWeaponsPrivate::AddRoofGrenadeLauncher(WeaponDataMap);
}
