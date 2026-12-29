// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnitData.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "UObject/Class.h"

#include "PDUnitNumbers.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/UnitDataHelpers/UnitDataHelpers.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDUnitDataPrivate
{
	template <typename KeyType, typename DataType>
	bool TryCopy(const TMap<KeyType, DataType>& Table, const KeyType Source, DataType& OutData)
	{
		const DataType* const Found = Table.Find(Source);
		if (Found == nullptr)
		{
			RTSFunctionLibrary::ReportError("PDUnitData: an entry to copy is missing: "
				+ FString::FromInt(static_cast<int32>(Source)));
			return false;
		}
		OutData = *Found;
		return true;
	}

	/** A touch: no shell, no splash, never misses and never empties. */
	void MakeContactWeapon(FWeaponData& Weapon, const float Damage, const float ArmorPen, const float SecondsBetween,
	                       const float ReachCm)
	{
		Weapon.DamageType = ERTSDamageType::Kinetic;
		Weapon.ShellType = EWeaponShellType::Shell_AP;
		Weapon.ShellTypes = {EWeaponShellType::Shell_AP};
		Weapon.TNTExplosiveGrams = 0.f;
		Weapon.ShrapnelRange = 0.f;
		Weapon.ShrapnelDamage = 0.f;
		Weapon.ShrapnelParticles = 0;
		Weapon.ShrapnelPen = 0.f;
		Weapon.BaseDamage = Damage;
		Weapon.ArmorPen = ArmorPen;
		Weapon.ArmorPenMaxRange = ArmorPen;
		Weapon.Range = ReachCm;
		Weapon.Accuracy = 100;
		Weapon.BaseCooldown = SecondsBetween;
		// A creature does not reload; a full magazine only makes it miss one beat.
		constexpr int32 StabsPerMagazine = 1000;
		Weapon.MagCapacity = StabsPerMagazine;
		Weapon.ReloadSpeed = SecondsBetween;
	}

	TArray<FUnitAbilityEntry> MakeAbilities(TArray<EAbilityID> Abilities)
	{
		constexpr int32 AbilitySlots = 15;
		while (Abilities.Num() < AbilitySlots)
		{
			Abilities.Add(EAbilityID::IdNoAbility);
		}
		return FAbilityHelpers::ConvertAbilityIdsToEntries(Abilities);
	}
}

void PDUnitData::AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
{
	using namespace PDUnitDataPrivate;
	FWeaponData Sting;
	if (TryCopy(WeaponDataMap, EWeaponName::Kar_98k, Sting))
	{
		using namespace PDUnitNumbers::Crawler;
		Sting.WeaponName = EWeaponName::PD_CrawlerSting;
		MakeContactWeapon(Sting, StingDamage, StingArmorPen, StingSecondsBetween, StingReachCm);
		WeaponDataMap.Add(Sting.WeaponName, Sting);
	}
	FWeaponData Drill;
	if (TryCopy(WeaponDataMap, EWeaponName::Kar_98k, Drill))
	{
		using namespace PDUnitNumbers::Ram;
		Drill.WeaponName = EWeaponName::PD_RamDrill;
		MakeContactWeapon(Drill, DrillDamage, DrillArmorPen, DrillSecondsBetween, DrillReachCm);
		WeaponDataMap.Add(Drill.WeaponName, Drill);
	}
	FWeaponData Quill;
	if (TryCopy(WeaponDataMap, EWeaponName::Pak40_3_L46_75MM, Quill))
	{
		using namespace PDUnitNumbers::QuillWalker;
		Quill.WeaponName = EWeaponName::PD_Quill;
		Quill.BaseDamage *= QuillDamageMlt;
		Quill.ArmorPen = QuillArmorPen;
		Quill.ArmorPenMaxRange = QuillArmorPenMaxRange;
		Quill.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(Quill.Range * QuillRangeMlt, 10);
		Quill.ReloadSpeed = QuillReloadSeconds;
		// A spike of glass, no explosive. AP keeps the numbers above as they are; the APCR of the Pak 40 changes them.
		Quill.ShellType = EWeaponShellType::Shell_AP;
		Quill.ShellTypes = {EWeaponShellType::Shell_AP};
		Quill.TNTExplosiveGrams = 0.f;
		Quill.ShrapnelRange = 0.f;
		Quill.ShrapnelDamage = 0.f;
		Quill.ShrapnelParticles = 0;
		WeaponDataMap.Add(Quill.WeaponName, Quill);
	}
}

void PDUnitData::AddTanks(TMap<ETankSubtype, FTankData>& TankDataMap)
{
	using namespace PDUnitDataPrivate;
	FTankData RamData;
	if (TryCopy(TankDataMap, ETankSubtype::Tank_PzIV_70, RamData))
	{
		using namespace PDUnitNumbers::Ram;
		RamData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(RamData.MaxHealth * HealthMlt, 10);
		RamData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(RamData.MaxHealth);
		RamData.VehicleRotationSpeed = TurnRate;
		RamData.VehicleMaxSpeedKmh = MaxSpeedKmh;
		RamData.VehicleReverseSpeedKmh = ReverseSpeedKmh;
		RamData.Abilities = MakeAbilities({
			EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
			EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdRotateTowards});
		TankDataMap.Add(ETankSubtype::Tank_PD_Ram, RamData);
	}
	FTankData WalkerData;
	if (TryCopy(TankDataMap, ETankSubtype::Tank_Marder, WalkerData))
	{
		using namespace PDUnitNumbers::QuillWalker;
		WalkerData.VehicleRotationSpeed = TurnRate;
		WalkerData.TurretRotationSpeed = TurretTurnRate;
		WalkerData.VehicleMaxSpeedKmh = MaxSpeedKmh;
		WalkerData.VehicleReverseSpeedKmh = ReverseSpeedKmh;
		WalkerData.Abilities = MakeAbilities({
			EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
			EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility,
			EAbilityID::IdNoAbility, EAbilityID::IdAttackGround});
		TankDataMap.Add(ETankSubtype::Tank_PD_QuillWalker, WalkerData);
	}
}

void PDUnitData::AddSquads(TMap<ESquadSubtype, FSquadData>& SquadDataMap)
{
	using namespace PDUnitDataPrivate;
	using namespace PDUnitNumbers::Crawler;
	FSquadData Pack;
	if (not TryCopy(SquadDataMap, ESquadSubtype::Squad_Ger_JagerTruppKar98k, Pack))
	{
		return;
	}
	Pack.MaxHealth = MaxHealth;
	Pack.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(Pack.MaxHealth);
	Pack.MaxWalkSpeedCms = WalkSpeedCms;
	Pack.MaxAcceleration = Acceleration;
	Pack.ExperienceWorth *= ExperienceWorthMlt;
	// Never stressed: no spraying and no running for cover.
	Pack.StressTolerance = 0.f;
	// No weapons to switch or pick up, and it fits in no vehicle or house.
	Pack.Abilities = MakeAbilities({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdPatrol, EAbilityID::IdRetreat});
	SquadDataMap.Add(ESquadSubtype::Squad_PD_Crawlers, Pack);
}
