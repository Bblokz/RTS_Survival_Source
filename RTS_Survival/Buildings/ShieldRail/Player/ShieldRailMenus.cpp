// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMenus.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Requirement/RTSRequirementHelpers/FRTSRequirementHelpers.h"
#include "RTS_Survival/Requirement/UnitRequirement/UnitRequirement.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "ShieldRailDepot.h"

#define LOCTEXT_NAMESPACE "ShieldRailMenus"

namespace ShieldRailMenusPrivate
{
	using FSlot = FTrainingLayoutSlot;
	using EBuilding = EBuildingExpansionType;

	FTrainingLayoutSubSection MakeTab(const FText& Name, const TArray<FTrainingLayoutSlot>& Slots)
	{
		FTrainingLayoutSubSection Tab;
		Tab.DisplayName = Name;
		Tab.Slots = Slots;
		while (Tab.Slots.Num() < TrainingLayoutConstants::SlotsPerSubSection)
		{
			Tab.Slots.Add(FSlot::Empty());
		}
		return Tab;
	}

	FTrainingLayoutBuilding MakeLayout(const TArray<FTrainingLayoutSubSection>& Tabs)
	{
		FTrainingLayoutBuilding Layout;
		// This side has no cards.
		Layout.bRequiresUnitCards = false;
		Layout.SubSections = Tabs;
		return Layout;
	}

	FTrainingLayoutBuilding MakeHeadquartersLayout()
	{
		return MakeLayout({
			MakeTab(LOCTEXT("Buildings", "Buildings"), {
				        FSlot::FieldDefense(EBuilding::BTX_RusBarracks),
				        FSlot::FieldDefense(EBuilding::BTX_RusFactory),
				        FSlot::FieldDefense(EBuilding::BTX_RusIndustrialRefinery),
				        FSlot::FieldDefense(EBuilding::BTX_RusResearchCenter),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailGunWorks),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailGuardsHouse),
				        FSlot::FieldDefense(EBuilding::BTX_RusAssemblyYard),
				        FSlot::FieldDefense(EBuilding::BTX_RusConstructionCrane),
				        FSlot::Tank(ETankSubtype::Tank_T34_Harvester)
			        }),
			MakeTab(LOCTEXT("Defenses", "Defenses"), {
				        FSlot::FieldDefense(EBuilding::BTX_RusRailPlate),
				        FSlot::FieldDefense(EBuilding::BTX_RusDShKPit),
				        FSlot::FieldDefense(EBuilding::BTX_Rus53KPit),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailBarrelThrower),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailB4Mound),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailKatyusha),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailTurret180),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailMagazine)
			        }),
			MakeTab(LOCTEXT("Rail", "Rail"), {
				        FSlot::FieldDefense(EBuilding::BTX_RusRailGunCar50MM),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailGunCarAuto),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailGunCar100MM),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailDropCart),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailWheelCart),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailCraneYard),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailRoundhouse),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailShellCart)
			        }),
			MakeTab(LOCTEXT("Barriers", "Barriers"), {
				        FSlot::FieldDefense(EBuilding::BTX_RusRailTrack),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailPassingBay),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailSiding),
				        FSlot::FieldDefense(EBuilding::BTX_GerBarbedWireLine),
				        FSlot::FieldDefense(EBuilding::BTX_GerHedgehogLine)
			        }),
			MakeTab(LOCTEXT("Support", "Support"), {
				        FSlot::FieldDefense(EBuilding::BTX_RusRailRepairBay),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailMedBay)
			        })
		});
	}

	FTrainingLayoutBuilding MakeBarracksLayout()
	{
		return MakeLayout({
			MakeTab(LOCTEXT("Infantry", "Infantry"), {
				        FSlot::Squad(ESquadSubtype::Squad_Rus_HazmatEngineers),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_Mosin),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_Okhotnik),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_Dyakonov),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_KorovinAssault),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_ROKS3_PPSH),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_RedHammer),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_ToxicGuard)
			        }),
			MakeTab(LOCTEXT("Guns", "Guns"), {
				        FSlot::Squad(ESquadSubtype::Squad_Rus_Maxim),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_53K_45MM),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_Zis_76MM),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_Bofors),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_80mm_Mortar)
			        })
		});
	}

	FTrainingLayoutBuilding MakeFactoryLayout()
	{
		return MakeLayout({
			MakeTab(LOCTEXT("LightVehicles", "Light"), {
				        FSlot::Tank(ETankSubtype::Tank_Ba12),
				        FSlot::Tank(ETankSubtype::Tank_Ba14),
				        FSlot::Tank(ETankSubtype::Tank_BTR152A),
				        FSlot::Tank(ETankSubtype::Tank_T26),
				        FSlot::Tank(ETankSubtype::Tank_BT7),
				        FSlot::Tank(ETankSubtype::Tank_T70),
				        FSlot::Tank(ETankSubtype::Tank_SU_76)
			        }),
			MakeTab(LOCTEXT("Halftracks", "Half-tracks"), {
				        FSlot::Tank(ETankSubtype::Tank_ZiS42),
				        FSlot::Tank(ETankSubtype::Tank_ZiS42_AA),
				        FSlot::Tank(ETankSubtype::Tank_M3_Halftrack),
				        FSlot::Tank(ETankSubtype::Tank_SU_57),
				        FSlot::Tank(ETankSubtype::Tank_M17)
			        }),
			MakeTab(LOCTEXT("MediumVehicles", "Medium"), {
				        FSlot::Tank(ETankSubtype::Tank_T34_76),
				        FSlot::Tank(ETankSubtype::Tank_T34_85),
				        FSlot::Tank(ETankSubtype::Tank_T34_AA),
				        FSlot::Tank(ETankSubtype::Tank_SU_85)
			        })
		});
	}

	FTrainingLayoutBuilding MakeAssemblyYardLayout()
	{
		return MakeLayout({
			MakeTab(LOCTEXT("HeavyVehicles", "Heavy"), {
				        FSlot::Tank(ETankSubtype::Tank_KV_1),
				        FSlot::Tank(ETankSubtype::Tank_SU_122),
				        FSlot::Tank(ETankSubtype::Tank_SU_100),
				        FSlot::Tank(ETankSubtype::Tank_IS_1),
				        FSlot::Tank(ETankSubtype::Tank_IS_2)
			        })
		});
	}

	// Not sold: SU-152, KS-30 and Ghosts of Stalingrad have no Blueprint of their own yet.
	FTrainingLayoutBuilding MakeGunWorksLayout()
	{
		return MakeLayout({
			MakeTab(LOCTEXT("HeavyGuns", "Heavy guns"), {
				        FSlot::Squad(ESquadSubtype::Squad_Rus_120mm_Mortar),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_BS3_100MM),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_M1938_122mm),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_ML20_152mm),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_B4_203mm)
			        }),
			MakeTab(LOCTEXT("AssaultGuns", "Assault guns"), {
				        FSlot::Tank(ETankSubtype::Tank_BM13),
				        FSlot::Tank(ETankSubtype::Tank_KV_2),
				        FSlot::Tank(ETankSubtype::Tank_ISU_152),
				        FSlot::Tank(ETankSubtype::Tank_ISU_130)
			        })
		});
	}

	FTrainingLayoutBuilding MakeGuardsHouseLayout()
	{
		return MakeLayout({
			MakeTab(LOCTEXT("Guards", "Guards"), {
				        FSlot::Squad(ESquadSubtype::Squad_Rus_ArmoredMosin),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_LargePTRS),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_RedHamerPTRS),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_HazmatBazooka),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_Tucha12T),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_Kvarc77),
				        FSlot::Squad(ESquadSubtype::Squad_Rus_CortexOfficer)
			        })
		});
	}

	FTrainingLayoutBuilding MakeRoundhouseLayout()
	{
		return MakeLayout({
			MakeTab(LOCTEXT("Train", "Train"), {
				        FSlot::FieldDefense(EBuilding::BTX_RusRailWagonMotor),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailWagonRocket),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailWagonFlak),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailWagonTroop),
				        FSlot::FieldDefense(EBuilding::BTX_RusRailTrainOrder)
			        })
		});
	}

	bool GetNeedsResearchCenter(const FTrainingOption& Option)
	{
		if (Option.UnitType == EAllUnitType::UNType_BuildingExpansion)
		{
			const EBuilding Building = static_cast<EBuilding>(Option.SubtypeValue);
			return Building == EBuilding::BTX_RusAssemblyYard || Building == EBuilding::BTX_RusRailTurret180 ||
				Building == EBuilding::BTX_RusRailKatyusha || Building == EBuilding::BTX_RusRailGuardsHouse;
		}
		if (Option.UnitType == EAllUnitType::UNType_Squad)
		{
			const ESquadSubtype Squad = static_cast<ESquadSubtype>(Option.SubtypeValue);
			return Squad == ESquadSubtype::Squad_Rus_RedHammer || Squad == ESquadSubtype::Squad_Rus_ToxicGuard ||
				Squad == ESquadSubtype::Squad_Rus_ML20_152mm || Squad == ESquadSubtype::Squad_Rus_B4_203mm;
		}
		const ETankSubtype Tank = static_cast<ETankSubtype>(Option.SubtypeValue);
		return Option.UnitType == EAllUnitType::UNType_Tank && (Tank == ETankSubtype::Tank_T34_85 ||
			Tank == ETankSubtype::Tank_T34_AA || Tank == ETankSubtype::Tank_SU_85 || Tank == ETankSubtype::Tank_KV_2 ||
			Tank == ETankSubtype::Tank_ISU_152 || Tank == ETankSubtype::Tank_ISU_130);
	}

	/** @return What has to stand first; BXT_Invalid without one. */
	EBuilding GetRequiredBuilding(const FTrainingOption& Option)
	{
		if (GetNeedsResearchCenter(Option))
		{
			return EBuilding::BTX_RusResearchCenter;
		}
		const bool bIsBuilding = Option.UnitType == EAllUnitType::UNType_BuildingExpansion;
		const EBuilding Building = static_cast<EBuilding>(Option.SubtypeValue);
		if (bIsBuilding && Building == EBuilding::BTX_RusFactory)
		{
			return EBuilding::BTX_RusBarracks;
		}
		if (bIsBuilding && Building == EBuilding::BTX_RusRailShellCart)
		{
			return EBuilding::BTX_RusRailMagazine;
		}
		const bool bNeedsFactory = Building == EBuilding::BTX_RusResearchCenter || Building == EBuilding::BTX_RusRailMagazine ||
			Building == EBuilding::BTX_RusRailGunCar100MM || Building == EBuilding::BTX_RusRailB4Mound ||
			Building == EBuilding::BTX_RusRailBarrelThrower || Building == EBuilding::BTX_RusRailRoundhouse ||
			Building == EBuilding::BTX_RusRailGunWorks;
		return bIsBuilding && bNeedsFactory ? EBuilding::BTX_RusFactory : EBuilding::BXT_Invalid;
	}
}

const FTrainingLayoutBuilding& ShieldRailMenus::GetHeadquartersLayout()
{
	static const FTrainingLayoutBuilding Layout = ShieldRailMenusPrivate::MakeHeadquartersLayout();
	return Layout;
}

const FTrainingLayoutBuilding* ShieldRailMenus::FindProductionLayout(const EBuildingExpansionType Building)
{
	static const FTrainingLayoutBuilding Barracks = ShieldRailMenusPrivate::MakeBarracksLayout();
	static const FTrainingLayoutBuilding Factory = ShieldRailMenusPrivate::MakeFactoryLayout();
	static const FTrainingLayoutBuilding AssemblyYard = ShieldRailMenusPrivate::MakeAssemblyYardLayout();
	static const FTrainingLayoutBuilding Roundhouse = ShieldRailMenusPrivate::MakeRoundhouseLayout();
	static const FTrainingLayoutBuilding GunWorks = ShieldRailMenusPrivate::MakeGunWorksLayout();
	static const FTrainingLayoutBuilding GuardsHouse = ShieldRailMenusPrivate::MakeGuardsHouseLayout();
	switch (Building)
	{
	case EBuildingExpansionType::BTX_RusRailGunWorks:
		return &GunWorks;
	case EBuildingExpansionType::BTX_RusRailGuardsHouse:
		return &GuardsHouse;
	case EBuildingExpansionType::BTX_RusRailRoundhouse:
		return &Roundhouse;
	case EBuildingExpansionType::BTX_RusBarracks:
		return &Barracks;
	case EBuildingExpansionType::BTX_RusFactory:
		return &Factory;
	case EBuildingExpansionType::BTX_RusAssemblyYard:
		return &AssemblyYard;
	default:
		return nullptr;
	}
}

TArray<EBuildingExpansionType> ShieldRailMenus::GetDepotEntries()
{
	TArray<EBuildingExpansionType> Entries;
	TArray<FTrainingLayoutSubSection> Tabs = GetHeadquartersLayout().SubSections;
	// Sold in the roundhouse, but by the same rules.
	Tabs.Append(FindProductionLayout(EBuildingExpansionType::BTX_RusRailRoundhouse)->SubSections);
	for (const FTrainingLayoutSubSection& Tab : Tabs)
	{
		for (const FTrainingLayoutSlot& Slot : Tab.Slots)
		{
			const bool bIsSoviet = Slot.FieldDefenseType != EBuildingExpansionType::BTX_GerBarbedWireLine &&
				Slot.FieldDefenseType != EBuildingExpansionType::BTX_GerHedgehogLine;
			if (Slot.UnitType == EAllUnitType::UNType_BuildingExpansion && bIsSoviet)
			{
				Entries.Add(Slot.FieldDefenseType);
			}
		}
	}
	return Entries;
}

TArray<TPair<ESquadSubtype, int32>> ShieldRailMenus::GetSquadSeconds()
{
	using namespace DeveloperSettings::GameBalance::TrainingTime;
	return {
		{ESquadSubtype::Squad_Rus_HazmatEngineers, BasicInfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_Mosin, BasicInfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_Okhotnik, ArmoredInfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_RedHammer, T2InfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_ToxicGuard, EliteInfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_ArmoredMosin, ArmoredInfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_LargePTRS, T2InfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_RedHamerPTRS, T2InfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_HazmatBazooka, T2InfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_Tucha12T, EliteInfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_Kvarc77, EliteInfantryTrainingTime},
		{ESquadSubtype::Squad_Rus_CortexOfficer, EliteInfantryTrainingTime}
	};
}

TArray<TPair<ETankSubtype, int32>> ShieldRailMenus::GetTankSeconds()
{
	return {{ETankSubtype::Tank_KV_2, DeveloperSettings::GameBalance::TrainingTime::T3HeavyTankTrainingTime}};
}

URTSRequirement* ShieldRailMenus::CreateRequirement(const FTrainingOption& Option, UObject* Outer)
{
	const EBuildingExpansionType Required = ShieldRailMenusPrivate::GetRequiredBuilding(Option);
	if (Required == EBuildingExpansionType::BXT_Invalid)
	{
		return nullptr;
	}
	return FRTS_RequirementHelpers::CreateUnitRequirement(
		Outer, FTrainingOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Required)));
}

#undef LOCTEXT_NAMESPACE
