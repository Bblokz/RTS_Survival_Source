// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWeaponData.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "UObject/Class.h"

#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace ShieldRailWeaponsPrivate
{
	bool TryCloneWeapon(const TMap<EWeaponName, FWeaponData>& WeaponDataMap, const EWeaponName Source,
	                    const EWeaponName NewName, FWeaponData& OutData)
	{
		const FWeaponData* const SourceData = WeaponDataMap.Find(Source);
		if (SourceData == nullptr)
		{
			RTSFunctionLibrary::ReportError("ShieldRailWeapons: source weapon missing for: "
				+ Global_GetWeaponDisplayName(NewName));
			return false;
		}
		OutData = *SourceData;
		OutData.WeaponName = NewName;
		return true;
	}

	void AddTurretGun(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		using namespace DeveloperSettings::GameBalance::Weapons;
		using namespace ShieldRailWeapons;
		FWeaponData Gun;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::B4_203MM_Pit, EWeaponName::Rail_180MM, Gun))
		{
			return;
		}
		Gun.WeaponCalibre = TurretGunCalibre;
		Gun.TNTExplosiveGrams = TurretGunTntGrams;
		Gun.BaseDamage = DamagePerMM * TurretGunCalibre
			+ GetCannonDamageTNTGrams(TurretGunTntGrams) * DamagePerTNTEquivalentGrams;
		Gun.Range = DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange;
		Gun.MagCapacity = TurretGunRounds;
		Gun.BaseCooldown = TurretGunSecondsBetweenBarrels;
		Gun.ReloadSpeed = TurretGunReloadSeconds;
		Gun.Accuracy = TurretGunAccuracy;
		Gun.ShrapnelRange = TurretGunCalibre * ShrapnelRangePerMM;
		Gun.ShrapnelDamage = GetCannonShrapnelDamage(TurretGunTntGrams);
		Gun.ShrapnelParticles = TurretGunCalibre * ShrapnelAmountPerMM;
		Gun.ShrapnelPen = TurretGunCalibre * ShrapnelPenPerMM;
		WeaponDataMap.Add(EWeaponName::Rail_180MM, Gun);
	}

	void AddKatyushaTurret(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		using namespace ShieldRailWeapons;
		FWeaponData Rockets;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Katyusha_M13_132MM, EWeaponName::Rail_Katyusha_M13, Rockets))
		{
			return;
		}
		Rockets.MagCapacity = KatyushaRockets;
		Rockets.BaseCooldown = KatyushaSecondsBetweenRockets;
		Rockets.ReloadSpeed = KatyushaReloadSeconds;
		WeaponDataMap.Add(EWeaponName::Rail_Katyusha_M13, Rockets);
	}

	void AddFireBarrel(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		using namespace ShieldRailWeapons;
		FWeaponData Barrel;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Fasswerfer_FuelDrum, EWeaponName::Rail_FireBarrel, Barrel))
		{
			return;
		}
		Barrel.Range = DeveloperSettings::GameBalance::Ranges::LightArtilleryRange;
		Barrel.MagCapacity = FireBarrels;
		Barrel.ReloadSpeed = FireBarrelReloadSeconds;
		Barrel.Accuracy = FireBarrelAccuracy;
		Barrel.GroundFire.RadiusCm = FireBarrelRadiusCm;
		Barrel.GroundFire.DurationSeconds = FireBarrelBurnSeconds;
		Barrel.GroundFire.DamagePerSecond = FireBarrelDamagePerSecond;
		WeaponDataMap.Add(EWeaponName::Rail_FireBarrel, Barrel);
	}
}

void ShieldRailWeapons::AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
{
	ShieldRailWeaponsPrivate::AddTurretGun(WeaponDataMap);
	ShieldRailWeaponsPrivate::AddKatyushaTurret(WeaponDataMap);
	ShieldRailWeaponsPrivate::AddFireBarrel(WeaponDataMap);
}
