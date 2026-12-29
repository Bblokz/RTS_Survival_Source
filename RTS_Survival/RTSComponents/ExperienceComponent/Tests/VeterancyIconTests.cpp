// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "UObject/Class.h"

namespace VeterancyIconTests
{
	// Freeze the reviewed roster size so even a new non-prefixed subtype requires an explicit review.
	template<typename TSubtype>
	void CheckRoster(FAutomationTestBase& Test, const EAllUnitType UnitType, const int32 ReviewedCount,
	                 const TSet<TSubtype>& SovietSubtypes, const EVeterancyIconSet SovietIcons,
	                 const EVeterancyIconSet OtherIcons)
	{
		const UEnum* const Subtypes = StaticEnum<TSubtype>();
		if (not Test.TestNotNull(TEXT("Reflected subtype enum"), Subtypes))
		{
			return;
		}
		// UHT adds one final MAX entry to each of these enums.
		const int32 SubtypeCount = Subtypes->NumEnums() - 1;
		Test.TestEqual(Subtypes->GetName() + TEXT(" roster changed. Review veterancy icons."), SubtypeCount, ReviewedCount);
		for (int32 Index = 0; Index < SubtypeCount; ++Index)
		{
			const uint8 Value = static_cast<uint8>(Subtypes->GetValueByIndex(Index));
			const bool bSoviet = SovietSubtypes.Contains(static_cast<TSubtype>(Value));
			const EVeterancyIconSet Actual = URTSExperienceComp::ResolveVeterancyIconSet(UnitType, Value);
			Test.TestEqual(Subtypes->GetNameStringByIndex(Index), Actual, bSoviet ? SovietIcons : OtherIcons);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVeterancyStandaloneTurretIconsTest, "RTS.Veterancy.Icons.StandaloneTurret",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVeterancyStandaloneTurretIconsTest::RunTest(const FString& Parameters)
{
	using ESubtype = EStandaloneTurretSubtype;
	constexpr int32 ReviewedCount = 8;
	const TSet<ESubtype> SovietSubtypes =
	{
		ESubtype::BallTurret_100mm, ESubtype::BallTurret_50mm, ESubtype::BallTurret_85mm, ESubtype::RocketTurret,
		ESubtype::SovietFlame, ESubtype::SovietShrapnel,
	};
	VeterancyIconTests::CheckRoster(*this, EAllUnitType::UNType_StandaloneTurret, ReviewedCount, SovietSubtypes,
	                                EVeterancyIconSet::EVI_RusVehicles, EVeterancyIconSet::EVI_GerVehicles);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVeterancyNomadicIconsTest, "RTS.Veterancy.Icons.Nomadic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVeterancyNomadicIconsTest::RunTest(const FString& Parameters)
{
	using ESubtype = ENomadicSubtype;
	constexpr int32 ReviewedCount = 15;
	const TSet<ESubtype> SovietSubtypes =
	{
		ESubtype::Nomadic_RusHq,
	};
	VeterancyIconTests::CheckRoster(*this, EAllUnitType::UNType_Nomadic, ReviewedCount, SovietSubtypes,
	                                EVeterancyIconSet::EVI_RusVehicles, EVeterancyIconSet::EVI_GerVehicles);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVeterancyTankIconsTest, "RTS.Veterancy.Icons.Tank",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVeterancyTankIconsTest::RunTest(const FString& Parameters)
{
	using ESubtype = ETankSubtype;
	constexpr int32 ReviewedCount = 146;
	const TSet<ESubtype> SovietSubtypes =
	{
		ESubtype::Tank_Ba12, ESubtype::Tank_Ba14, ESubtype::Tank_ZilAmmo, ESubtype::Tank_ZilFuel,
		ESubtype::Tank_SovietTanker, ESubtype::Tank_BT7, ESubtype::Tank_T26, ESubtype::Tank_BT7_4,
		ESubtype::Tank_T70, ESubtype::Tank_T70F, ESubtype::Tank_SU_76, ESubtype::Tank_T34_85,
		ESubtype::Tank_T34_100, ESubtype::Tank_T34_76, ESubtype::Tank_T34_AA, ESubtype::Tank_T34_76_L,
		ESubtype::Tank_T34E, ESubtype::Tank_SU_85, ESubtype::Tank_SU_85_L, ESubtype::Tank_SU_100,
		ESubtype::Tank_SU_122, ESubtype::Tank_T44_100L, ESubtype::Tank_T35, ESubtype::Tank_KV_1,
		ESubtype::Tank_KV_2, ESubtype::Tank_KV_1E, ESubtype::Tank_KV_1_Arc, ESubtype::Tank_T28,
		ESubtype::Tank_T28F, ESubtype::Tank_IS_1, ESubtype::Tank_KV_IS, ESubtype::Tank_IS_2, ESubtype::Tank_IS_3,
		ESubtype::Tank_IS_3_Flame, ESubtype::Tank_KV_5, ESubtype::Tank_SU_152, ESubtype::Tank_FuelTrain,
		ESubtype::Tank_LightTrain, ESubtype::Tank_MediumTrain, ESubtype::Tank_HeavyTrain, ESubtype::Tank_ISU_152,
		ESubtype::Tank_T34_Harvester, ESubtype::Tank_T44_155, ESubtype::Tank_IS6, ESubtype::Tank_SMK,
		ESubtype::Tank_ISU_130, ESubtype::Tank_BM13, ESubtype::Tank_MS1, ESubtype::Tank_KV3,
		ESubtype::Tank_BTR152A, ESubtype::Tank_GAZMM_72K, ESubtype::Tank_T50,
		ESubtype::Tank_ZiS42, ESubtype::Tank_ZiS42_AA, ESubtype::Tank_M3_Halftrack, ESubtype::Tank_SU_57, ESubtype::Tank_M17,
		// Director of Forge and Director of Harvest versions.
		ESubtype::Tank_T34_85_Karusel, ESubtype::Tank_T34_85_Yozh, ESubtype::Tank_T34_85_Rubin,
		ESubtype::Tank_T34_100_Yozh, ESubtype::Tank_T34_100_Nakal, ESubtype::Tank_SU_100_Thresher,
		ESubtype::Tank_SU_100_RedSickle, ESubtype::Tank_KV_2_Kletka, ESubtype::Tank_KV_2_Kuvalda,
		ESubtype::Tank_SU_76_Burdock, ESubtype::Tank_SU_76_Stork, ESubtype::Tank_T28_Cheshuya,
		ESubtype::Tank_T28_Domna, ESubtype::Tank_T28_Harvest_ThreeSisters, ESubtype::Tank_T28_Harvest_ColdStore,
		ESubtype::Tank_SU_122_Rezak, ESubtype::Tank_SU_122_Kovsh, ESubtype::Tank_T26_OxTeam,
		ESubtype::Tank_T26_Weevils, ESubtype::Tank_BT7_Runner, ESubtype::Tank_T70_CropDuster,
		ESubtype::Tank_T70_SeedDrill, ESubtype::Tank_KV_1_Garden, ESubtype::Tank_KV_1_Homestead,
		ESubtype::Tank_T34_76_Pastukh,
	};
	VeterancyIconTests::CheckRoster(*this, EAllUnitType::UNType_Tank, ReviewedCount, SovietSubtypes,
	                                EVeterancyIconSet::EVI_RusVehicles, EVeterancyIconSet::EVI_GerVehicles);
	VeterancyIconTests::CheckRoster(*this, EAllUnitType::UNType_Harvester, ReviewedCount, SovietSubtypes,
	                                EVeterancyIconSet::EVI_RusVehicles, EVeterancyIconSet::EVI_GerVehicles);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVeterancySquadIconsTest, "RTS.Veterancy.Icons.Squad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVeterancySquadIconsTest::RunTest(const FString& Parameters)
{
	using ESubtype = ESquadSubtype;
	constexpr int32 ReviewedCount = 64;
	const TSet<ESubtype> SovietSubtypes =
	{
		ESubtype::Squad_Rus_Zis_57MM, ESubtype::Squad_Rus_Zis_76MM, ESubtype::Squad_Rus_Bofors,
		ESubtype::Squad_Rus_KS30_130MM, ESubtype::Squad_Rus_80mm_Mortar, ESubtype::Squad_Rus_120mm_Mortar,
		ESubtype::Squad_Rus_M1938_122mm, ESubtype::Squad_Rus_Maxim, ESubtype::Squad_Rus_DShK,
		ESubtype::Squad_Rus_HazmatEngineers, ESubtype::Squad_Rus_HazmatBazooka, ESubtype::Squad_Rus_Mosin,
		ESubtype::Squad_Rus_Okhotnik, ESubtype::Squad_Rus_LargePTRS, ESubtype::Squad_Rus_RedHammer,
		ESubtype::Squad_Rus_RedHamerPTRS, ESubtype::Squad_Rus_ToxicGuard, ESubtype::Squad_Rus_GhostsOfStalingrad,
		ESubtype::Squad_Rus_Kvarc77, ESubtype::Squad_Rus_Tucha12T, ESubtype::Squad_Rus_CortexOfficer,
		ESubtype::Squad_Rus_LargeMixBasic, ESubtype::Squad_Rus_LargeMixT2, ESubtype::Squad_Rus_Medic,
		ESubtype::Squad_Rus_B4_203mm, ESubtype::Squad_Rus_53K_45MM, ESubtype::Squad_Rus_ML20_152mm,
		ESubtype::Squad_Rus_BS3_100MM, ESubtype::Squad_Rus_Dyakonov, ESubtype::Squad_Rus_KorovinAssault,
		ESubtype::Squad_Rus_ROKS3_PPSH, ESubtype::Squad_Rus_ArmoredMosin, ESubtype::Squad_Rus_TankCrew,
	};
	VeterancyIconTests::CheckRoster(*this, EAllUnitType::UNType_Squad, ReviewedCount, SovietSubtypes,
	                                EVeterancyIconSet::EVI_RusInfantry, EVeterancyIconSet::EVI_GerInfantry);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVeterancyAircraftIconsTest, "RTS.Veterancy.Icons.Aircraft",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVeterancyAircraftIconsTest::RunTest(const FString& Parameters)
{
	using ESubtype = EAircraftSubtype;
	constexpr int32 ReviewedCount = 16;
	const TSet<ESubtype> SovietSubtypes =
	{
		ESubtype::Aircraft_PE8, ESubtype::Aircraft_PE8_4x1000, ESubtype::Aircraft_PE8_1x3000,
		ESubtype::Aircraft_PE2, ESubtype::Aircraft_Sturmovic, ESubtype::Aircraft_Yak, ESubtype::Aircraft_MiG21,
		ESubtype::Aircraft_Su2, ESubtype::Aircraft_Su2Attack,
	};
	VeterancyIconTests::CheckRoster(*this, EAllUnitType::UNType_Aircraft, ReviewedCount, SovietSubtypes,
	                                EVeterancyIconSet::EVI_RusVehicles, EVeterancyIconSet::EVI_GerAircraft);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVeterancyBuildingExpansionIconsTest, "RTS.Veterancy.Icons.BuildingExpansion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVeterancyBuildingExpansionIconsTest::RunTest(const FString& Parameters)
{
	using ESubtype = EBuildingExpansionType;
	constexpr int32 ReviewedCount = 106;
	const TSet<ESubtype> SovietSubtypes =
	{
		ESubtype::BTX_Bunker05_WithTurrets, ESubtype::BTX_Bunker05, ESubtype::BTX_Bunker02_ZIS,
		ESubtype::BTX_Bunker02_204MM, ESubtype::BTX_RusBunkerMG, ESubtype::BTX_RusBoforsPosition,
		ESubtype::BTX_RusGuardTower, ESubtype::BTX_RusLongCamoBunker, ESubtype::BTX_RusDomeBunker,
		ESubtype::BTX_RusWall, ESubtype::BTX_RusGate, ESubtype::BTX_RusBarracks, ESubtype::BTX_RusFactory,
		ESubtype::BTX_RusAmmoStorage, ESubtype::BTX_RusResearchCenter, ESubtype::BTX_RusPlatformFactory,
		ESubtype::BTX_RusCoolingTowers, ESubtype::BTX_RusFuelStorage1, ESubtype::BTX_RusFuelStorage2,
		ESubtype::BTX_Rus_SuppliesStorage, ESubtype::BTX_RusIndustrialRefinery, ESubtype::BTX_RusAquirfierVertical,
		ESubtype::BTX_RusAquirfier, ESubtype::BTX_RusWarehouse, ESubtype::BTX_RusChemicalPlant,
		ESubtype::BTX_RusAntenna, ESubtype::BTX_RusMegaBunker, ESubtype::BTX_RusB4HowitzerPit,
		ESubtype::BTX_RusTurretPillbox, ESubtype::BTX_RusDShKPit, ESubtype::BTX_Rus53KPit,
		ESubtype::BTX_RusML20Pit, ESubtype::BTX_RusBS3Pit, ESubtype::BTX_RusAmpulometPit,
		ESubtype::BTX_Rus53KSectorPit, ESubtype::BTX_Rus120MortarPit, ESubtype::BTX_RusAssemblyYard,
		ESubtype::BTX_RusTripleCrownBunker, ESubtype::BTX_RusAirControlTower, ESubtype::BTX_RusConstructionCrane,
		ESubtype::BTX_RusTrenchDShK, ESubtype::BTX_RusColdMortar, ESubtype::BTX_RusAirDropField,
		ESubtype::BTX_RusRepairPost, ESubtype::BTX_RusWallPlatform, ESubtype::BTX_RusFuelDepot,
		ESubtype::BTX_RusRailTurret180, ESubtype::BTX_RusRailB4Mound, ESubtype::BTX_RusRailKatyusha,
		ESubtype::BTX_RusRailBarrelThrower,
	};
	VeterancyIconTests::CheckRoster(*this, EAllUnitType::UNType_BuildingExpansion, ReviewedCount, SovietSubtypes,
	                                EVeterancyIconSet::EVI_RusVehicles, EVeterancyIconSet::EVI_GerVehicles);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
