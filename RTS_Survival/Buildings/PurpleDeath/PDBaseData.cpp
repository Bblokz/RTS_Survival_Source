// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDBaseData.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "UObject/Class.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpDataHelpers.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitData.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDBaseDataPrivate
{
	void AddNest(TMap<EBuildingExpansionType, FBxpData>& BuildingDataMap)
	{
		namespace Numbers = PDBaseNumbers::Nest;
		FBxpData Nest;
		Nest.ConstructionTime = Numbers::ConstructionSeconds;
		Nest.Health = DeveloperSettings::GameBalance::UnitHealth::T2NomadicBuildingHealth * Numbers::HealthShareOfTier2;
		Nest.VisionRadius = DeveloperSettings::GameBalance::VisionRadii::BuildingVision::T2BuildingVisionRadius;
		Nest.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Numbers::Radixite},
			{ERTSResourceType::Resource_Metal, Numbers::Metal},
		});
		Nest.Abilities = BxpHelpers::BxpHelpers::NotArmedBxpAbilities;
		Nest.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(Nest.Health);
		BuildingDataMap.Add(EBuildingExpansionType::BTX_PD_Nest, Nest);
	}

	void AddWormWell(TMap<EBuildingExpansionType, FBxpData>& BuildingDataMap)
	{
		namespace Numbers = PDBaseNumbers::WormWell;
		FBxpData Well;
		Well.ConstructionTime = Numbers::ConstructionSeconds;
		Well.Health = DeveloperSettings::GameBalance::UnitHealth::T2NomadicBuildingHealth * Numbers::HealthShareOfTier2;
		Well.VisionRadius = DeveloperSettings::GameBalance::VisionRadii::BuildingVision::T2BuildingVisionRadius;
		Well.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Numbers::Radixite},
			{ERTSResourceType::Resource_Metal, Numbers::Metal},
		});
		Well.Abilities = BxpHelpers::BxpHelpers::NotArmedBxpAbilities;
		Well.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(Well.Health);
		BuildingDataMap.Add(EBuildingExpansionType::BTX_PD_WormWell, Well);
	}

	void AddGlassKiln(TMap<EBuildingExpansionType, FBxpData>& BuildingDataMap)
	{
		namespace Numbers = PDBaseNumbers::GlassKiln;
		FBxpData Kiln;
		Kiln.ConstructionTime = Numbers::ConstructionSeconds;
		Kiln.Health = DeveloperSettings::GameBalance::UnitHealth::T2NomadicBuildingHealth * Numbers::HealthShareOfTier2;
		Kiln.VisionRadius = DeveloperSettings::GameBalance::VisionRadii::BuildingVision::T2BuildingVisionRadius;
		Kiln.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Numbers::Radixite},
			{ERTSResourceType::Resource_Metal, Numbers::Metal},
		});
		Kiln.Abilities = BxpHelpers::BxpHelpers::ArmedBxpAbilities;
		Kiln.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(Kiln.Health);
		BuildingDataMap.Add(EBuildingExpansionType::BTX_PD_GlassKiln, Kiln);
	}

	void AddCloudChimney(TMap<EBuildingExpansionType, FBxpData>& BuildingDataMap)
	{
		namespace Numbers = PDBaseNumbers::CloudChimney;
		FBxpData Chimney;
		Chimney.ConstructionTime = Numbers::ConstructionSeconds;
		Chimney.Health = DeveloperSettings::GameBalance::UnitHealth::T2NomadicBuildingHealth * Numbers::HealthShareOfTier2;
		Chimney.VisionRadius = DeveloperSettings::GameBalance::VisionRadii::BuildingVision::T2BuildingVisionRadius;
		Chimney.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Numbers::Radixite},
			{ERTSResourceType::Resource_Metal, Numbers::Metal},
		});
		Chimney.Abilities = BxpHelpers::BxpHelpers::NotArmedBxpAbilities;
		Chimney.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(Chimney.Health);
		BuildingDataMap.Add(EBuildingExpansionType::BTX_PD_CloudChimney, Chimney);
	}

	void AddNerveKnot(TMap<EBuildingExpansionType, FBxpData>& BuildingDataMap)
	{
		namespace Numbers = PDBaseNumbers::NerveKnot;
		FBxpData Knot;
		Knot.ConstructionTime = Numbers::ConstructionSeconds;
		Knot.Health = DeveloperSettings::GameBalance::UnitHealth::T2NomadicBuildingHealth * Numbers::HealthShareOfTier2;
		Knot.VisionRadius = DeveloperSettings::GameBalance::VisionRadii::BuildingVision::T2BuildingVisionRadius;
		Knot.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Numbers::Radixite},
			{ERTSResourceType::Resource_Metal, Numbers::Metal},
		});
		Knot.Abilities = BxpHelpers::BxpHelpers::NotArmedBxpAbilities;
		Knot.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(Knot.Health);
		BuildingDataMap.Add(EBuildingExpansionType::BTX_PD_NerveKnot, Knot);
	}
}

void PDBaseData::AddBuildings(TMap<EBuildingExpansionType, FBxpData>& BuildingDataMap)
{
	namespace Numbers = PDBaseNumbers::Heart;
	FBxpData Heart;
	Heart.ConstructionTime = Numbers::ConstructionSeconds;
	Heart.Health = DeveloperSettings::GameBalance::UnitHealth::NomadicHQBuildingHealth * Numbers::HealthShareOfHQ;
	Heart.VisionRadius = DeveloperSettings::GameBalance::VisionRadii::BuildingVision::HQVisionRadius;
	Heart.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Numbers::Radixite},
		{ERTSResourceType::Resource_Metal, Numbers::Metal},
	});
	Heart.Abilities = BxpHelpers::BxpHelpers::NotArmedBxpAbilities;
	Heart.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(Heart.Health);
	BuildingDataMap.Add(EBuildingExpansionType::BTX_PD_Heart, Heart);
	PDBaseDataPrivate::AddNest(BuildingDataMap);
	PDBaseDataPrivate::AddWormWell(BuildingDataMap);
	PDBaseDataPrivate::AddCloudChimney(BuildingDataMap);
	PDBaseDataPrivate::AddNerveKnot(BuildingDataMap);
	PDBaseDataPrivate::AddGlassKiln(BuildingDataMap);
}

void PDBaseData::AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
{
	namespace Numbers = PDBaseNumbers::HornBow;
	FWeaponData Bow;
	if (not PDUnitData::TryCopy(WeaponDataMap, EWeaponName::Pak40_3_L46_75MM, Bow))
	{
		return;
	}
	Bow.WeaponName = EWeaponName::PD_HornBow;
	Bow.BaseDamage *= Numbers::DamageMlt;
	Bow.ArmorPen = Numbers::ArmorPen;
	Bow.ArmorPenMaxRange = Numbers::ArmorPenMaxRange;
	Bow.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(Bow.Range * Numbers::RangeMlt, 10);
	Bow.ReloadSpeed = Numbers::ReloadSeconds;
	Bow.MagCapacity = 1;
	// A spine of glass, no explosive. AP keeps the numbers above as they are; the APCR of the Pak 40 changes them.
	Bow.ShellType = EWeaponShellType::Shell_AP;
	Bow.ShellTypes = {EWeaponShellType::Shell_AP};
	Bow.TNTExplosiveGrams = 0.f;
	Bow.ShrapnelRange = 0.f;
	Bow.ShrapnelDamage = 0.f;
	Bow.ShrapnelParticles = 0;
	WeaponDataMap.Add(Bow.WeaponName, Bow);
}
