// Copyright (C) Bas Blokzijl - All rights reserved.

#include "GermanFactionVariantWeaponData.h"

#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace GermanFactionVariantWeaponsPrivate
{
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM_FireProjectileBonus;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelDamagePerTNTGram;
	using DeveloperSettings::GameBalance::Weapons::MortarAOEMlt;
	using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt;
	using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelDamageMlt;
	using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
	using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelPenMlt;
	using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
	using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt;
	using DeveloperSettings::GameBalance::Weapons::GetCannonDamageTNTGrams;
	using DeveloperSettings::GameBalance::Weapons::GetCannonShrapnelDamage;
	using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;

	/**
	 * @brief Copies an existing entry under a new name.
	 * @param WeaponDataMap Map with the source entry.
	 * @param SourceName Entry to copy.
	 * @param NewName Name of the copy.
	 * @param OutData The copy; the caller changes it and adds it to the map.
	 * @return False, with an error report, when the source is missing.
	 */
	bool TryCloneWeapon(const TMap<EWeaponName, FWeaponData>& WeaponDataMap, const EWeaponName SourceName,
	                    const EWeaponName NewName, FWeaponData& OutData)
	{
		const FWeaponData* const SourceData = WeaponDataMap.Find(SourceName);
		if (not SourceData)
		{
			RTSFunctionLibrary::ReportError("GermanFactionVariantWeapons: source weapon missing for: "
				+ Global_GetWeaponDisplayName(NewName));
			return false;
		}
		OutData = *SourceData;
		OutData.WeaponName = NewName;
		return true;
	}

	void SetHeOnly(FWeaponData& WeaponData)
	{
		WeaponData.ShellType = EWeaponShellType::Shell_HE;
		WeaponData.ShellTypes = {EWeaponShellType::Shell_HE};
	}

	void SetFiredHeArmorPen(FWeaponData& WeaponData, const float FiredArmorPen)
	{
		WeaponData.ArmorPen = FiredArmorPen / HE_ArmorPenMlt;
		WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	}

	/** Particles and shrapnel pen follow the calibre, as for the Katyusha rocket. */
	void SetCalibreOfRocket(FWeaponData& WeaponData, const float Calibre)
	{
		WeaponData.WeaponCalibre = Calibre;
		WeaponData.ShrapnelParticles = Calibre * ShrapnelAmountPerMM / HE_ShrapnelParticlesMlt;
		WeaponData.ShrapnelPen = Calibre * ShrapnelPenPerMM;
	}

	// Trommel 21: the Panzerwerfer's flight with the 21 cm Moerser's warhead, one rocket at a time.
	void AddTrommelRocket(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		constexpr float TrommelSpeedMlt = 0.8f;
		FWeaponData TrommelData;
		FWeaponData WarheadData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Panzerwerfer, EWeaponName::Rocket_210MM_Trommel, TrommelData)
			|| not TryCloneWeapon(WeaponDataMap, EWeaponName::Morser_18_210MM_TW, EWeaponName::Rocket_210MM_Trommel,
			                      WarheadData))
		{
			return;
		}
		SetHeOnly(TrommelData);
		TrommelData.WeaponCalibre = WarheadData.WeaponCalibre;
		TrommelData.TNTExplosiveGrams = WarheadData.TNTExplosiveGrams;
		TrommelData.BaseDamage = WarheadData.BaseDamage;
		TrommelData.ArmorPen = WarheadData.ArmorPen;
		TrommelData.ArmorPenMaxRange = WarheadData.ArmorPenMaxRange;
		TrommelData.ShrapnelRange = WarheadData.ShrapnelRange;
		TrommelData.ShrapnelDamage = WarheadData.ShrapnelDamage;
		TrommelData.ShrapnelParticles = WarheadData.ShrapnelParticles;
		TrommelData.ShrapnelPen = WarheadData.ShrapnelPen;
		TrommelData.MagCapacity = 5;
		TrommelData.BaseCooldown = 2.5f;
		TrommelData.ReloadSpeed = 45.f;
		TrommelData.Accuracy = 30;
		TrommelData.ProjectileMovementSpeed = BaseProjectileSpeed * TrommelSpeedMlt;
		WeaponDataMap.Add(EWeaponName::Rocket_210MM_Trommel, TrommelData);
	}

	// Donnerkorb and the Wespe rack share the 32 cm rocket: wide splash like the incendiary rocket, weak against tanks.
	void AddHeavyRockets(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		constexpr float HeavyRocketCalibre = 320.f;
		constexpr float HeavyRocketSplashMlt = 1.5f;
		FWeaponData RocketData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Katyusha_M13_132MM, EWeaponName::Rocket_320MM_Donnerkorb,
		                       RocketData))
		{
			return;
		}
		SetCalibreOfRocket(RocketData, HeavyRocketCalibre);
		RocketData.BaseDamage = (DamagePerMM * HeavyRocketCalibre
			+ RocketData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) / HE_DamageMlt;
		SetFiredHeArmorPen(RocketData, GermanFactionVariantWeapons::HeavyRocketFiredArmorPen);
		RocketData.ShrapnelRange = HeavyRocketCalibre * ShrapnelRangePerMM * HeavyRocketSplashMlt / HE_ShrapnelRangeMlt;
		RocketData.Range = DeveloperSettings::GameBalance::Ranges::LightArtilleryRange;
		RocketData.MagCapacity = 6;
		RocketData.BaseCooldown = 0.6f;
		RocketData.ReloadSpeed = 50.f;
		RocketData.Accuracy = 24;
		WeaponDataMap.Add(EWeaponName::Rocket_320MM_Donnerkorb, RocketData);

		RocketData.WeaponName = EWeaponName::Rocket_320MM_WespeRack;
		RocketData.MagCapacity = 8;
		RocketData.ReloadSpeed = 55.f;
		RocketData.Accuracy = 20;
		WeaponDataMap.Add(EWeaponName::Rocket_320MM_WespeRack, RocketData);
	}

	// Katzenwurf: a quarter of the M-13 rocket, many of them.
	void AddKatzenwurfRocket(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		constexpr float KatzenwurfCalibre = 80.f;
		constexpr float KatzenwurfWarheadMlt = 0.25f;
		constexpr float KatzenwurfFiredArmorPen = 12.f;
		FWeaponData RocketData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Katyusha_M13_132MM, EWeaponName::Rocket_80MM_Katzenwurf,
		                       RocketData))
		{
			return;
		}
		SetCalibreOfRocket(RocketData, KatzenwurfCalibre);
		RocketData.TNTExplosiveGrams *= KatzenwurfWarheadMlt;
		RocketData.BaseDamage *= KatzenwurfWarheadMlt;
		RocketData.ShrapnelDamage *= KatzenwurfWarheadMlt;
		RocketData.ShrapnelRange = KatzenwurfCalibre * ShrapnelRangePerMM * MortarAOEMlt / HE_ShrapnelRangeMlt;
		SetFiredHeArmorPen(RocketData, KatzenwurfFiredArmorPen);
		RocketData.Range = DeveloperSettings::GameBalance::Ranges::LightArtilleryRange;
		RocketData.MagCapacity = 18;
		RocketData.BaseCooldown = 0.3f;
		RocketData.ReloadSpeed = 45.f;
		RocketData.Accuracy = 22;
		WeaponDataMap.Add(EWeaponName::Rocket_80MM_Katzenwurf, RocketData);
	}

	// Drillingsmoerser: three smaller Sturmtiger shells on the Katyusha's rail flight.
	void AddDrillingRocket(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		constexpr float DrillingCalibre = 300.f;
		FWeaponData RocketData;
		FWeaponData Rw61Data;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Katyusha_M13_132MM, EWeaponName::Rocket_300MM_Drilling,
		                       RocketData)
			|| not TryCloneWeapon(WeaponDataMap, EWeaponName::RW61_Mortar_380MM, EWeaponName::Rocket_300MM_Drilling,
			                      Rw61Data))
		{
			return;
		}
		using GermanFactionVariantWeapons::DrillingWarheadInRw61Shells;
		SetCalibreOfRocket(RocketData, DrillingCalibre);
		RocketData.TNTExplosiveGrams = Rw61Data.TNTExplosiveGrams * DrillingWarheadInRw61Shells;
		RocketData.BaseDamage = Rw61Data.BaseDamage * DrillingWarheadInRw61Shells;
		// The plan compares splash with the RW61's stored values, so these are stored values too.
		RocketData.ShrapnelRange = 500.f;
		RocketData.ShrapnelDamage = 320.f;
		RocketData.ShrapnelPen = Rw61Data.ShrapnelPen;
		RocketData.ArmorPen = Rw61Data.ArmorPen * DrillingWarheadInRw61Shells;
		RocketData.ArmorPenMaxRange = Rw61Data.ArmorPenMaxRange * DrillingWarheadInRw61Shells;
		RocketData.Range = Rw61Data.Range;
		RocketData.Accuracy = Rw61Data.Accuracy;
		RocketData.MagCapacity = 3;
		RocketData.BaseCooldown = 0.6f;
		RocketData.ReloadSpeed = 32.f;
		WeaponDataMap.Add(EWeaponName::Rocket_300MM_Drilling, RocketData);
	}

	// Foehn: the small Panzerwerfer rocket as HE. The warhead counts as 25 mm, about 60% of that rocket's damage.
	void AddFoehnRocket(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		constexpr float FoehnWarheadCalibre = 25.f;
		// Panzerschreck filler per millimetre, as the source rocket.
		constexpr float FoehnTntPerMM = 55.f / 88.f;
		FWeaponData RocketData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Panzerwerfer_Small, EWeaponName::Rocket_73MM_Foehn,
		                       RocketData))
		{
			return;
		}
		constexpr float FiredTntGrams = FoehnTntPerMM * FoehnWarheadCalibre;
		SetHeOnly(RocketData);
		RocketData.WeaponCalibre = FoehnWarheadCalibre;
		RocketData.TNTExplosiveGrams = FiredTntGrams / HE_TNTExplosiveGramsMlt;
		RocketData.BaseDamage = (DamagePerMM * FoehnWarheadCalibre + FiredTntGrams * DamagePerTNTEquivalentGrams)
			/ HE_DamageMlt;
		SetFiredHeArmorPen(RocketData,
		                   DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM * FoehnWarheadCalibre);
		RocketData.ShrapnelRange = FoehnWarheadCalibre * ShrapnelRangePerMM / HE_ShrapnelRangeMlt;
		RocketData.ShrapnelDamage = FiredTntGrams * ShrapnelDamagePerTNTGram / HE_ShrapnelDamageMlt;
		RocketData.ShrapnelParticles = FMath::Max(
			1, FMath::RoundToInt(FoehnWarheadCalibre * ShrapnelAmountPerMM / HE_ShrapnelParticlesMlt));
		RocketData.ShrapnelPen = FoehnWarheadCalibre * ShrapnelPenPerMM / HE_ShrapnelPenMlt;
		RocketData.Range = DeveloperSettings::GameBalance::Ranges::MediumCannonRange;
		RocketData.MagCapacity = 40;
		RocketData.BaseCooldown = 0.05f;
		RocketData.ReloadSpeed = 40.f;
		RocketData.Accuracy = 55;
		WeaponDataMap.Add(EWeaponName::Rocket_73MM_Foehn, RocketData);
	}

	// Fasswerfer: a slow, arcing fuel drum; most of the damage is the burning ground.
	void AddFuelDrum(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		using namespace DeveloperSettings::GameBalance::Ranges;
		constexpr float DrumCalibre = 200.f;
		constexpr float DrumCalibreDamageMlt = 0.6f;
		constexpr float DrumSplashMlt = 1.5f;
		constexpr float DrumSpeedMlt = 0.45f;
		constexpr float DrumArmorPen = 10.f;
		FWeaponData DrumData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Rocket_320mm_Incendiary, EWeaponName::Fasswerfer_FuelDrum,
		                       DrumData))
		{
			return;
		}
		DrumData.WeaponCalibre = DrumCalibre;
		DrumData.BaseDamage = DamagePerMM * DrumCalibre * DrumCalibreDamageMlt
			+ DamagePerMM_FireProjectileBonus * DrumCalibre;
		DrumData.Range = FMath::Max(
			MediumFlameRange * GermanFactionVariantWeapons::FasswerferRangeMltOfMediumFlame, LightCannonRange);
		DrumData.ArmorPen = DrumArmorPen;
		DrumData.ArmorPenMaxRange = DrumArmorPen;
		DrumData.MagCapacity = 1;
		DrumData.BaseCooldown = 1.f;
		DrumData.ReloadSpeed = 14.f;
		DrumData.Accuracy = 60;
		DrumData.ShrapnelRange = DrumCalibre * ShrapnelRangePerMM * DrumSplashMlt;
		DrumData.ShrapnelParticles = DrumCalibre * ShrapnelAmountPerMM;
		DrumData.ProjectileMovementSpeed = BaseProjectileSpeed * DrumSpeedMlt;
		DrumData.GroundFire.RadiusCm = 550.f;
		DrumData.GroundFire.DurationSeconds = 12.f;
		DrumData.GroundFire.DamagePerSecond = 28.f;
		DrumData.GroundFire.VfxScale = 2.4f;
		WeaponDataMap.Add(EWeaponName::Fasswerfer_FuelDrum, DrumData);
	}

	void AddHowitzersAndMortar(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		using namespace GermanFactionVariantWeapons;
		FWeaponData GunData;
		if (TryCloneWeapon(WeaponDataMap, EWeaponName::sFH18_150MM_Bollwerk, EWeaponName::E25_Howitzer_150MM_HE, GunData))
		{
			SetHeOnly(GunData);
			GunData.MagCapacity = 1;
			GunData.ReloadSpeed *= E25ReloadMltOfBollwerk;
			WeaponDataMap.Add(EWeaponName::E25_Howitzer_150MM_HE, GunData);
		}
		if (TryCloneWeapon(WeaponDataMap, EWeaponName::Mortar_120MM, EWeaponName::Mortar_120MM_Jaguar, GunData))
		{
			SetHeOnly(GunData);
			GunData.MagCapacity = 1;
			GunData.ReloadSpeed = 8.f;
			WeaponDataMap.Add(EWeaponName::Mortar_120MM_Jaguar, GunData);
		}
		if (TryCloneWeapon(WeaponDataMap, EWeaponName::LeFH_18_105MM, EWeaponName::LeFH_18_105MM_Sdkfz251, GunData))
		{
			SetHeOnly(GunData);
			GunData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
				FMath::RoundToInt(GunData.Range * HowitzerSdkfz251RangeMlt), 100);
			GunData.MagCapacity = 1;
			GunData.ReloadSpeed = 12.f;
			WeaponDataMap.Add(EWeaponName::LeFH_18_105MM_Sdkfz251, GunData);
		}
	}

	// Infernus: the IS-3 flame gun that also sets the ground alight, and two ordinary Flamm 15 sprayers.
	void AddInfernusFlames(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		FWeaponData FlameData;
		if (TryCloneWeapon(WeaponDataMap, EWeaponName::FlammIS3, EWeaponName::ThermalProjector_Infernus, FlameData))
		{
			FlameData.GroundFire.RadiusCm = 300.f;
			FlameData.GroundFire.DurationSeconds = 8.f;
			FlameData.GroundFire.DamagePerSecond = 20.f;
			FlameData.GroundFire.FullArmorPen = 20.f;
			FlameData.GroundFire.ArmorPenFallOff = 5.f;
			FlameData.GroundFire.MaxArmorPen = 40.f;
			FlameData.GroundFire.VfxScale = 1.5f;
			WeaponDataMap.Add(EWeaponName::ThermalProjector_Infernus, FlameData);
		}
		if (TryCloneWeapon(WeaponDataMap, EWeaponName::Flamm15, EWeaponName::Sprayer_Infernus, FlameData))
		{
			WeaponDataMap.Add(EWeaponName::Sprayer_Infernus, FlameData);
		}
	}

	// Coil Breacher: between the 38(t) rail gun and the Rail Bunker, paid for with range.
	void AddCoilBreacherRailgun(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		constexpr float CoilBreacherCalibre = 60.f;
		FWeaponData RailData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::TigerRail_100MM_Railgun,
		                       EWeaponName::Pz38t_CoilBreacher_60MM_Railgun, RailData))
		{
			return;
		}
		RailData.WeaponCalibre = CoilBreacherCalibre;
		RailData.BaseDamage = 300.f;
		RailData.ArmorPen = 320.f;
		RailData.ArmorPenMaxRange = 290.f;
		RailData.Range = DeveloperSettings::GameBalance::Ranges::LightCannonRange;
		RailData.MagCapacity = 1;
		RailData.ReloadSpeed = 14.f;
		RailData.BaseCooldown = 3.f;
		RailData.Accuracy = 85;
		RailData.ShrapnelRange = CoilBreacherCalibre * ShrapnelRangePerMM;
		RailData.ShrapnelParticles = CoilBreacherCalibre * ShrapnelAmountPerMM;
		RailData.ShrapnelPen = CoilBreacherCalibre * ShrapnelPenPerMM;
		WeaponDataMap.Add(EWeaponName::Pz38t_CoilBreacher_60MM_Railgun, RailData);
	}

	// Long Rail: its own name, because the hand-held rail gun and the other Panzer IV H versions share the source.
	void AddLongRailgun(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		FWeaponData RailData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::GerRailGun30MM, EWeaponName::PzIVH_LongRail_30MM_Railgun,
		                       RailData))
		{
			return;
		}
		RailData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			FMath::RoundToInt(RailData.Range * GermanFactionVariantWeapons::LongRailRangeMlt), 10);
		WeaponDataMap.Add(EWeaponName::PzIVH_LongRail_30MM_Railgun, RailData);
	}

	// Turntable Magazine: over a long fight as many shots as the three-round Mobile Battery it replaces,
	// but in one long burst.
	void AddDrehkranzGun(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		FWeaponData GunData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::Pak_t_L_43_47MM, EWeaponName::Pak_t_L_43_47MM_Drehkranz,
		                       GunData))
		{
			return;
		}
		// The magazine mesh has fourteen places and turns one place in 0.9 s, so keep both numbers in step with it.
		GunData.MagCapacity = 14;
		GunData.BaseCooldown = 1.6f;
		GunData.ReloadSpeed = 16.f;
		WeaponDataMap.Add(EWeaponName::Pak_t_L_43_47MM_Drehkranz, GunData);
	}

	// Howitzer shells fired straight at the target. Their splash bonus comes from ACPPGameState::ApplyArtilleryAoeBonus.
	void AddDirectFireHowitzers(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		using namespace DeveloperSettings::GameBalance::Ranges;
		FWeaponData GunData;
		if (TryCloneWeapon(WeaponDataMap, EWeaponName::sIG_33_150MM, EWeaponName::sIG_33_150MM_Direct, GunData))
		{
			SetHeOnly(GunData);
			GunData.Range = MediumAssaultCannonRange;
			GunData.MagCapacity = 1;
			GunData.ReloadSpeed = 15.f;
			WeaponDataMap.Add(EWeaponName::sIG_33_150MM_Direct, GunData);
		}
		if (TryCloneWeapon(WeaponDataMap, EWeaponName::LeFH_18_105MM, EWeaponName::StuH42_105MM, GunData))
		{
			SetHeOnly(GunData);
			GunData.Range = MediumCannonRange;
			GunData.ReloadSpeed = 9.f;
			GunData.Accuracy = 80;
			// The source flies at half speed because it is lobbed.
			GunData.ProjectileMovementSpeed = DeveloperSettings::GamePlay::Projectile::HEProjectileSpeed;
			WeaponDataMap.Add(EWeaponName::StuH42_105MM, GunData);
		}
	}

	// Fortress Breaker: the 200 mm siege gun scaled to 240 mm. More damage per shell, slower, and it has to come close.
	void AddFestungsbrecherGun(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		constexpr float FestungsbrecherCalibre = 240.f;
		constexpr float FestungsbrecherTntGrams = 1700.f;
		FWeaponData GunData;
		if (not TryCloneWeapon(WeaponDataMap, EWeaponName::StuH_200MM_DirectSiege,
		                       EWeaponName::Moerser_240MM_Festungsbrecher, GunData))
		{
			return;
		}
		SetHeOnly(GunData);
		GunData.WeaponCalibre = FestungsbrecherCalibre;
		GunData.TNTExplosiveGrams = FestungsbrecherTntGrams;
		GunData.BaseDamage = DamagePerMM * FestungsbrecherCalibre
			+ GetCannonDamageTNTGrams(FestungsbrecherTntGrams) * DamagePerTNTEquivalentGrams;
		SetFiredHeArmorPen(GunData, GermanFactionVariantWeapons::FestungsbrecherFiredArmorPen);
		GunData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			FMath::RoundToInt(GunData.Range * GermanFactionVariantWeapons::FestungsbrecherRangeMltOfDirectSiege), 100);
		GunData.MagCapacity = 1;
		GunData.ReloadSpeed = 28.f;
		GunData.Accuracy = 90;
		GunData.ShrapnelRange = FestungsbrecherCalibre * ShrapnelRangePerMM;
		GunData.ShrapnelDamage = GetCannonShrapnelDamage(FestungsbrecherTntGrams);
		GunData.ShrapnelParticles = FestungsbrecherCalibre * ShrapnelAmountPerMM;
		GunData.ShrapnelPen = FestungsbrecherCalibre * ShrapnelPenPerMM;
		WeaponDataMap.Add(EWeaponName::Moerser_240MM_Festungsbrecher, GunData);
	}
}

void GermanFactionVariantWeapons::AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
{
	using namespace GermanFactionVariantWeaponsPrivate;
	AddTrommelRocket(WeaponDataMap);
	AddHeavyRockets(WeaponDataMap);
	AddKatzenwurfRocket(WeaponDataMap);
	AddDrillingRocket(WeaponDataMap);
	AddFoehnRocket(WeaponDataMap);
	AddFuelDrum(WeaponDataMap);
	AddHowitzersAndMortar(WeaponDataMap);
	AddInfernusFlames(WeaponDataMap);
	AddCoilBreacherRailgun(WeaponDataMap);
	AddLongRailgun(WeaponDataMap);
	AddDrehkranzGun(WeaponDataMap);
	AddDirectFireHowitzers(WeaponDataMap);
	AddFestungsbrecherGun(WeaponDataMap);
}
