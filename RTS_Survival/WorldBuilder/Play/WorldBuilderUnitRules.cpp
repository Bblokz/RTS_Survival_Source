// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderUnitRules.h"

#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WorldBuilderUnitRulesPrivate
{
	bool GetIsTeamWeapon(const ESquadSubtype Squad)
	{
		switch (Squad)
		{
		case ESquadSubtype::Squad_Ger_PaK38:
		case ESquadSubtype::Squad_Ger_PaK40:
		case ESquadSubtype::Squad_Rus_Zis_57MM:
		case ESquadSubtype::Squad_Rus_Zis_76MM:
		case ESquadSubtype::Squad_Ger_37mmFlak:
		case ESquadSubtype::Squad_Ger_88mmFlak:
		case ESquadSubtype::Squad_Rus_Bofors:
		case ESquadSubtype::Squad_Rus_KS30_130MM:
		case ESquadSubtype::Squad_Ger_GrW42_80mm:
		case ESquadSubtype::Squad_Rus_80mm_Mortar:
		case ESquadSubtype::Squad_Rus_120mm_Mortar:
		case ESquadSubtype::Squad_Ger_LefH18:
		case ESquadSubtype::Squad_Ger_210MM_Morser:
		case ESquadSubtype::Squad_Ger_SFH18_150mm:
		case ESquadSubtype::Squad_Ger_Nebelwerfer:
		case ESquadSubtype::Squad_Rus_M1938_122mm:
		case ESquadSubtype::Squad_Rus_Maxim:
		case ESquadSubtype::Squad_Rus_DShK:
		case ESquadSubtype::Squad_Rus_B4_203mm:
		case ESquadSubtype::Squad_Rus_53K_45MM:
		case ESquadSubtype::Squad_Rus_ML20_152mm:
		case ESquadSubtype::Squad_Rus_BS3_100MM:
			return true;
		default:
			return false;
		}
	}

	TOptional<EWorldBuilderUnitKind> GetKindOfTank(const ETankSubtype Tank)
	{
		if (Global_GetIsArmoredCar(Tank))
		{
			return EWorldBuilderUnitKind::ArmoredCars;
		}
		if (Global_GetIsLightTank(Tank))
		{
			return EWorldBuilderUnitKind::LightTanks;
		}
		if (Global_GetIsMediumTank(Tank))
		{
			return EWorldBuilderUnitKind::MediumTanks;
		}
		if (Global_GetIsHeavyTank(Tank))
		{
			return EWorldBuilderUnitKind::HeavyTanks;
		}
		return {};
	}

	/** The enum of the subtypes that a kind of training option counts in; null when it has none. */
	const UEnum* GetSubtypes(const EAllUnitType Type)
	{
		switch (Type)
		{
		case EAllUnitType::UNType_Squad: return StaticEnum<ESquadSubtype>();
		case EAllUnitType::UNType_Tank: return StaticEnum<ETankSubtype>();
		case EAllUnitType::UNType_Nomadic: return StaticEnum<ENomadicSubtype>();
		case EAllUnitType::UNType_Aircraft: return StaticEnum<EAircraftSubtype>();
		default: return nullptr;
		}
	}

	void AddAllowed(const FTrainingOption& Unit, const FWorldBuilderPlayerRules& Rules, TArray<FTrainingOption>& Allowed)
	{
		const TOptional<EWorldBuilderUnitKind> Kind = WorldBuilderUnitRules::GetKind(Unit);
		if (not Kind.IsSet() || not Rules.GetIsBlocked(Kind.GetValue()))
		{
			Allowed.Add(Unit);
		}
	}
}

TOptional<EWorldBuilderUnitKind> WorldBuilderUnitRules::GetKind(const FTrainingOption& Unit)
{
	using namespace WorldBuilderUnitRulesPrivate;
	switch (Unit.UnitType)
	{
	case EAllUnitType::UNType_Squad:
		return GetIsTeamWeapon(static_cast<ESquadSubtype>(Unit.SubtypeValue)) ? EWorldBuilderUnitKind::TeamWeapons
		                                                                       : EWorldBuilderUnitKind::Infantry;
	case EAllUnitType::UNType_Tank:
		return GetKindOfTank(static_cast<ETankSubtype>(Unit.SubtypeValue));
	case EAllUnitType::UNType_Aircraft:
		return EWorldBuilderUnitKind::Aircraft;
	default:
		return {};
	}
}

ENomadicSubtype WorldBuilderUnitRules::GetGameBuilding(const EWorldBuilderBuilding Building)
{
	switch (Building)
	{
	case EWorldBuilderBuilding::Refinery: return ENomadicSubtype::Nomadic_GerRefinery;
	case EWorldBuilderBuilding::MetalVault: return ENomadicSubtype::Nomadic_GerMetalVault;
	case EWorldBuilderBuilding::GammaFacility: return ENomadicSubtype::Nomadic_GerGammaFacility;
	case EWorldBuilderBuilding::LightFactory: return ENomadicSubtype::Nomadic_GerLightSteelForge;
	case EWorldBuilderBuilding::MechanizedDepot: return ENomadicSubtype::Nomadic_GerMechanizedDepot;
	case EWorldBuilderBuilding::Armory: return ENomadicSubtype::Nomadic_GerArmory;
	case EWorldBuilderBuilding::TrainingCentre: return ENomadicSubtype::Nomadic_GerTrainingCentre;
	case EWorldBuilderBuilding::TankFactory: return ENomadicSubtype::Nomadic_GerMedTankFactory;
	case EWorldBuilderBuilding::CommunicationCenter: return ENomadicSubtype::Nomadic_GerCommunicationCenter;
	case EWorldBuilderBuilding::Airbase: return ENomadicSubtype::Nomadic_GerAirbase;
	case EWorldBuilderBuilding::ExperimentalFactory: return ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory;
	default: return ENomadicSubtype::Nomadic_GerBarracks;
	}
}

TArray<FTrainingOption> WorldBuilderUnitRules::ListAllowed(const FWorldBuilderPlayerRules& Rules)
{
	using namespace WorldBuilderUnitRulesPrivate;
	TArray<FTrainingOption> Allowed;
	const UEnum* const Types = StaticEnum<EAllUnitType>();
	for (int32 TypeIndex = 0; TypeIndex < Types->NumEnums() - 1; ++TypeIndex)
	{
		const EAllUnitType Type = static_cast<EAllUnitType>(Types->GetValueByIndex(TypeIndex));
		const UEnum* const Subtypes = GetSubtypes(Type);
		// Types without an enum here are never blocked, so any number of theirs stays open.
		const int32 Count = Subtypes ? Subtypes->NumEnums() - 1 : MAX_uint8 + 1;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int64 Value = Subtypes ? Subtypes->GetValueByIndex(Index) : Index;
			AddAllowed(FTrainingOption(Type, static_cast<uint8>(Value)), Rules, Allowed);
		}
	}
	return Allowed;
}

bool WorldBuilderUnitRules::GetIsOnMap(AActor* const Unit)
{
	if (not RTSFunctionLibrary::RTSIsValid(Unit))
	{
		return false;
	}
	if (const ASquadUnit* const Soldier = Cast<ASquadUnit>(Unit); IsValid(Soldier))
	{
		return not Soldier->GetIsInParachuteDrop();
	}
	ASquadController* const Squad = Cast<ASquadController>(Unit);
	if (not IsValid(Squad) || not Squad->GetIsInParachuteDrop())
	{
		return true;
	}
	return Squad->GetSquadUnitsChecked().ContainsByPredicate([](const ASquadUnit* const Soldier)
	{
		return IsValid(Soldier) && not Soldier->GetIsInParachuteDrop();
	});
}
