// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnitData.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "UObject/Class.h"

#include "PDUnitNumbers.h"
#include "RTS_Survival/Buildings/PurpleDeath/PDBaseData.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/UnitDataHelpers/UnitDataHelpers.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDWormData.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

void PDUnitData::MakeContactWeapon(FWeaponData& Weapon, const float Damage, const float ArmorPen,
                                   const float SecondsBetween, const float ReachCm)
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

TArray<FUnitAbilityEntry> PDUnitData::MakeAbilities(TArray<EAbilityID> Abilities)
{
	constexpr int32 AbilitySlots = 15;
	while (Abilities.Num() < AbilitySlots)
	{
		Abilities.Add(EAbilityID::IdNoAbility);
	}
	return FAbilityHelpers::ConvertAbilityIdsToEntries(Abilities);
}

void PDUnitData::AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
{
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
	FWeaponData RoofSting;
	if (TryCopy(WeaponDataMap, EWeaponName::Kar_98k, RoofSting))
	{
		using namespace PDUnitNumbers::Latcher;
		RoofSting.WeaponName = EWeaponName::PD_LatcherSting;
		// The range is where it looks for a target by itself, from its middle; it leaps from further off than it stabs.
		constexpr float HalfLengthOfTwoHulls = 600.f;
		MakeContactWeapon(RoofSting, StabDamage, StabArmorPen, StabSecondsBetween, LeapGapCm + HalfLengthOfTwoHulls);
		WeaponDataMap.Add(RoofSting.WeaponName, RoofSting);
	}
	FWeaponData BurstData;
	if (TryCopy(WeaponDataMap, EWeaponName::Kar_98k, BurstData))
	{
		using namespace PDUnitNumbers::Burster;
		BurstData.WeaponName = EWeaponName::PD_BursterBurst;
		constexpr float HalfLengthOfTwoHulls = 500.f;
		MakeContactWeapon(BurstData, DirectDamage, AreaMaxArmorPen, SwellSeconds, BurstReachCm + HalfLengthOfTwoHulls);
		// Only shown: the creature deals the damage itself, once.
		BurstData.ShrapnelRange = AreaRadiusCm;
		BurstData.ShrapnelDamage = AreaDamage;
		WeaponDataMap.Add(BurstData.WeaponName, BurstData);
	}
	FWeaponData Pod;
	if (TryCopy(WeaponDataMap, EWeaponName::Mortar_120MM, Pod))
	{
		using namespace PDUnitNumbers::MortarBloom;
		Pod.WeaponName = EWeaponName::PD_SporePod;
		Pod.BaseDamage *= PodDamageMlt;
		Pod.ShrapnelDamage *= PodAreaDamageMlt;
		Pod.ShrapnelRange *= PodAreaRangeMlt;
		Pod.ReloadSpeed = PodReloadSeconds;
		WeaponDataMap.Add(Pod.WeaponName, Pod);
	}
	FWeaponData PurpleBite;
	if (TryCopy(WeaponDataMap, EWeaponName::Kar_98k, PurpleBite))
	{
		using namespace PDUnitNumbers::PurpleSwarm;
		PurpleBite.WeaponName = EWeaponName::PD_PurpleSwarmBite;
		// The range is where it looks for prey; armour does not matter to what crawls through every slit.
		MakeContactWeapon(PurpleBite, SoldierDamagePerSecond * SecondsBetweenBites, Armor, SecondsBetweenBites, HuntRangeCm);
		WeaponDataMap.Add(PurpleBite.WeaponName, PurpleBite);
	}
	FWeaponData RustBite;
	if (TryCopy(WeaponDataMap, EWeaponName::Kar_98k, RustBite))
	{
		using namespace PDUnitNumbers::RustSwarm;
		RustBite.WeaponName = EWeaponName::PD_RustSwarmBite;
		MakeContactWeapon(RustBite, VehicleDamagePerSecond * SecondsBetweenBites, Armor, SecondsBetweenBites, HuntRangeCm);
		WeaponDataMap.Add(RustBite.WeaponName, RustBite);
	}
	PDWormData::AddWeapons(WeaponDataMap);
	PDBaseData::AddWeapons(WeaponDataMap);
}

void PDUnitData::AddTanks(TMap<ETankSubtype, FTankData>& TankDataMap)
{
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
	const TArray<EAbilityID> ContactAbilities = {
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdRotateTowards};
	FTankData LatcherData;
	if (TryCopy(TankDataMap, ETankSubtype::Tank_PzII_F, LatcherData))
	{
		using namespace PDUnitNumbers::Latcher;
		LatcherData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(LatcherData.MaxHealth * HealthMlt, 10);
		LatcherData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(LatcherData.MaxHealth);
		LatcherData.VehicleRotationSpeed = TurnRate;
		LatcherData.VehicleMaxSpeedKmh = MaxSpeedKmh;
		LatcherData.VehicleReverseSpeedKmh = ReverseSpeedKmh;
		LatcherData.Abilities = MakeAbilities(ContactAbilities);
		TankDataMap.Add(ETankSubtype::Tank_PD_Latcher, LatcherData);
	}
	FTankData BursterData;
	if (TryCopy(TankDataMap, ETankSubtype::Tank_PzII_F, BursterData))
	{
		using namespace PDUnitNumbers::Burster;
		BursterData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(BursterData.MaxHealth * HealthMlt, 10);
		BursterData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(BursterData.MaxHealth);
		BursterData.VehicleRotationSpeed = TurnRate;
		BursterData.VehicleMaxSpeedKmh = MaxSpeedKmh;
		BursterData.VehicleReverseSpeedKmh = ReverseSpeedKmh;
		BursterData.Abilities = MakeAbilities(ContactAbilities);
		TankDataMap.Add(ETankSubtype::Tank_PD_Burster, BursterData);
	}
	FTankData BloomData;
	if (TryCopy(TankDataMap, ETankSubtype::Tank_Wespe, BloomData))
	{
		using namespace PDUnitNumbers::MortarBloom;
		BloomData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(BloomData.MaxHealth * HealthMlt, 10);
		BloomData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(BloomData.MaxHealth);
		BloomData.VehicleRotationSpeed = TurnRate;
		BloomData.TurretRotationSpeed = TubeTurnRate;
		BloomData.VehicleMaxSpeedKmh = MaxSpeedKmh;
		BloomData.VehicleReverseSpeedKmh = ReverseSpeedKmh;
		BloomData.Abilities = MakeAbilities({
			EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
			EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility,
			EAbilityID::IdNoAbility, EAbilityID::IdAttackGround});
		TankDataMap.Add(ETankSubtype::Tank_PD_MortarBloom, BloomData);
	}
	FTankData HuskData;
	if (TryCopy(TankDataMap, ETankSubtype::Tank_T34_85, HuskData))
	{
		// The same tank, with somebody else at the levers.
		TankDataMap.Add(ETankSubtype::Tank_PD_HuskTank, HuskData);
	}
	FTankData CarrierData;
	if (TryCopy(TankDataMap, ETankSubtype::Tank_PzII_F, CarrierData))
	{
		using namespace PDUnitNumbers::Carrier;
		CarrierData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(CarrierData.MaxHealth * HealthMlt, 10);
		CarrierData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(CarrierData.MaxHealth);
		CarrierData.VehicleRotationSpeed = TurnRate;
		CarrierData.VehicleMaxSpeedKmh = MaxSpeedKmh;
		CarrierData.VehicleReverseSpeedKmh = MaxSpeedKmh;
		// Its cargo adds the order to drop the pack by itself.
		CarrierData.Abilities = MakeAbilities({EAbilityID::IdNoAbility, EAbilityID::IdMove, EAbilityID::IdStop});
		TankDataMap.Add(ETankSubtype::Tank_PD_Carrier, CarrierData);
	}
	AddClouds(TankDataMap);
	PDWormData::AddTanks(TankDataMap);
}

void PDUnitData::AddClouds(TMap<ETankSubtype, FTankData>& TankDataMap)
{
	struct FCloud
	{
		ETankSubtype Subtype;
		float HealthMlt;
		float TurnRate;
		float SpeedKmh;
		bool bHunts;
	};
	using namespace PDUnitNumbers;
	const FCloud Clouds[] = {
		{ETankSubtype::Tank_PD_PurpleSwarm, PurpleSwarm::HealthMlt, PurpleSwarm::TurnRate, PurpleSwarm::MaxSpeedKmh, true},
		{ETankSubtype::Tank_PD_RustSwarm, RustSwarm::HealthMlt, RustSwarm::TurnRate, RustSwarm::MaxSpeedKmh, true},
		{ETankSubtype::Tank_PD_SporeFog, SporeFog::HealthMlt, SporeFog::TurnRate, SporeFog::MaxSpeedKmh, false}};
	for (const FCloud& Cloud : Clouds)
	{
		FTankData Data;
		if (not TryCopy(TankDataMap, ETankSubtype::Tank_PzII_F, Data))
		{
			return;
		}
		Data.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(Data.MaxHealth * Cloud.HealthMlt, 10);
		Data.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(Data.MaxHealth);
		Data.VehicleRotationSpeed = Cloud.TurnRate;
		Data.VehicleMaxSpeedKmh = Cloud.SpeedKmh;
		Data.VehicleReverseSpeedKmh = Cloud.SpeedKmh;
		Data.Abilities = MakeAbilities({
			Cloud.bHunts ? EAbilityID::IdAttack : EAbilityID::IdNoAbility, EAbilityID::IdMove, EAbilityID::IdStop});
		TankDataMap.Add(Cloud.Subtype, Data);
	}
}

void PDUnitData::AddSquads(TMap<ESquadSubtype, FSquadData>& SquadDataMap)
{
	AddCrawlers(SquadDataMap);
	AddHuskSquad(SquadDataMap);
}

void PDUnitData::AddCrawlers(TMap<ESquadSubtype, FSquadData>& SquadDataMap)
{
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
	// No weapons to switch or pick up. What it enters is a Carrier: APDCrawlerSquad refuses everything else.
	Pack.Abilities = MakeAbilities({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdPatrol, EAbilityID::IdRetreat,
		EAbilityID::IdNoAbility, EAbilityID::IdEnterCargo});
	SquadDataMap.Add(ESquadSubtype::Squad_PD_Crawlers, Pack);
}

void PDUnitData::AddHuskSquad(TMap<ESquadSubtype, FSquadData>& SquadDataMap)
{
	using namespace PDUnitNumbers::HuskSquad;
	FSquadData Husks;
	if (not TryCopy(SquadDataMap, ESquadSubtype::Squad_Rus_Mosin, Husks))
	{
		return;
	}
	Husks.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(Husks.MaxHealth * HealthMlt, 5);
	Husks.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(Husks.MaxHealth);
	Husks.MaxWalkSpeedCms *= WalkSpeedMlt;
	// Never stressed: no spraying and no running for cover.
	Husks.StressTolerance = 0.f;
	// They keep the rifles they had, pick nothing up and climb into nothing.
	Husks.Abilities = MakeAbilities({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdPatrol, EAbilityID::IdRetreat,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround});
	SquadDataMap.Add(ESquadSubtype::Squad_PD_HuskSquad, Husks);
}
