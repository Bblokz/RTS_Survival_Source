// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormData.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "UObject/Class.h"

#include "PDWormNumbers.h"
#include "RTS_Survival/Game/GameState/UnitDataHelpers/UnitDataHelpers.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDWormDataPrivate
{
	struct FBite
	{
		EWeaponName Name;
		float Damage;
		float ArmorPen;
		float SecondsBetween;
		float ReachCm;
	};

	struct FHullNumbers
	{
		ETankSubtype Subtype;
		// The existing unit it stands beside.
		ETankSubtype Beside;
		float HealthMlt;
		float TurnRate;
		float MaxSpeedKmh;
		float ReverseSpeedKmh;
	};

	/** Slot of the ability bar that the Ram leaves empty. */
	constexpr int32 WorkerSlot = 4;

	void AddHull(TMap<ETankSubtype, FTankData>& Tanks, const FHullNumbers& Numbers, const bool bIsLight)
	{
		const FTankData* const Beside = Tanks.Find(Numbers.Beside);
		const FTankData* const Ram = Tanks.Find(ETankSubtype::Tank_PD_Ram);
		if (not Beside || not Ram)
		{
			RTSFunctionLibrary::ReportError("PDWormData: a vehicle to copy is missing for "
				+ FString::FromInt(static_cast<int32>(Numbers.Subtype)));
			return;
		}
		FTankData Worm = *Beside;
		Worm.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(Worm.MaxHealth * Numbers.HealthMlt, 10);
		Worm.ResistancesAndDamageMlt = bIsLight
			? FUnitResistanceDataHelpers::GetILightArmorResistances(Worm.MaxHealth)
			: FUnitResistanceDataHelpers::GetIMediumArmorResistances(Worm.MaxHealth);
		Worm.VehicleRotationSpeed = Numbers.TurnRate;
		Worm.VehicleMaxSpeedKmh = Numbers.MaxSpeedKmh;
		Worm.VehicleReverseSpeedKmh = Numbers.ReverseSpeedKmh;
		Worm.Abilities = Ram->Abilities;
		Tanks.Add(Numbers.Subtype, Worm);
	}

	void AddWorkerAbility(TMap<ETankSubtype, FTankData>& Tanks)
	{
		FTankData* const Reclaimer = Tanks.Find(ETankSubtype::Tank_PD_Reclaimer);
		const TArray<FUnitAbilityEntry> Scavenge = FAbilityHelpers::ConvertAbilityIdsToEntries({EAbilityID::IdScavenge});
		if (Reclaimer && Reclaimer->Abilities.IsValidIndex(WorkerSlot) && not Scavenge.IsEmpty())
		{
			Reclaimer->Abilities[WorkerSlot] = Scavenge[0];
		}
	}
}

void PDWormData::AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
{
	using namespace PDWormNumbers;
	const FWeaponData* const Drill = WeaponDataMap.Find(EWeaponName::PD_RamDrill);
	if (not Drill)
	{
		RTSFunctionLibrary::ReportError("PDWormData: the Ram's drill is missing, so the worms have no weapons");
		return;
	}
	// A copy: adding to the map moves its entries.
	const FWeaponData Contact = *Drill;
	const PDWormDataPrivate::FBite Bites[] = {
		{EWeaponName::PD_BurrowerBite, Burrower::BiteDamage, Burrower::BiteArmorPen, Burrower::BiteSecondsBetween,
			Burrower::BiteReachCm},
		{EWeaponName::PD_ReclaimerBite, Reclaimer::BiteDamage, Reclaimer::BiteArmorPen, Reclaimer::BiteSecondsBetween,
			Reclaimer::BiteReachCm},
		{EWeaponName::PD_LasherStylet, Lasher::StabDamage, Lasher::StabArmorPen, Lasher::StabSecondsBetween,
			Lasher::CoilReachCm},
		{EWeaponName::PD_RootRunnerDrill, RootRunner::DrillDamage, RootRunner::DrillArmorPen,
			RootRunner::DrillSecondsBetween, RootRunner::DrillReachCm}};
	for (const PDWormDataPrivate::FBite& Bite : Bites)
	{
		FWeaponData Weapon = Contact;
		Weapon.WeaponName = Bite.Name;
		Weapon.BaseDamage = Bite.Damage;
		Weapon.ArmorPen = Bite.ArmorPen;
		Weapon.ArmorPenMaxRange = Bite.ArmorPen;
		Weapon.BaseCooldown = Bite.SecondsBetween;
		Weapon.ReloadSpeed = Bite.SecondsBetween;
		Weapon.Range = Bite.ReachCm;
		WeaponDataMap.Add(Bite.Name, Weapon);
	}
}

void PDWormData::AddTanks(TMap<ETankSubtype, FTankData>& TankDataMap)
{
	using namespace PDWormNumbers;
	using PDWormDataPrivate::AddHull;
	constexpr bool bIsLight = true;
	constexpr float SameHealth = 1.f;
	AddHull(TankDataMap, {ETankSubtype::Tank_PD_Burrower, ETankSubtype::Tank_PzIII_M, Burrower::HealthMlt,
		Burrower::TurnRate, Burrower::MaxSpeedKmh, Burrower::ReverseSpeedKmh}, not bIsLight);
	AddHull(TankDataMap, {ETankSubtype::Tank_PD_Reclaimer, ETankSubtype::Tank_PzI_Harvester, SameHealth,
		Reclaimer::TurnRate, Reclaimer::MaxSpeedKmh, Reclaimer::ReverseSpeedKmh}, not bIsLight);
	AddHull(TankDataMap, {ETankSubtype::Tank_PD_Lasher, ETankSubtype::Tank_PzIII_M, Lasher::HealthMlt,
		Lasher::TurnRate, Lasher::MaxSpeedKmh, Lasher::ReverseSpeedKmh}, not bIsLight);
	AddHull(TankDataMap, {ETankSubtype::Tank_PD_RootRunner, ETankSubtype::Tank_PzII_Luchs, RootRunner::HealthMlt,
		RootRunner::TurnRate, RootRunner::MaxSpeedKmh, RootRunner::ReverseSpeedKmh}, bIsLight);
	PDWormDataPrivate::AddWorkerAbility(TankDataMap);
}
