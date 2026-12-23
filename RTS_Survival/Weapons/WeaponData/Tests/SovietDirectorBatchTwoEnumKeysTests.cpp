// Copyright (C) Bas Blokzijl - All rights reserved.

// Pins the enum values added for the second batch of Director of Forge and Director of Harvest vehicles. Blueprints,
// data tables and saves store these numbers, so a reorder must fail here.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Behaviours/Icons/BehaviourIcon.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityTypes/AimAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ApplyBehaviourAbilityComponent/BehaviourAbilityTypes/BehaviourAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInType/DigInType.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/ModeAbilityTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSovietDirectorBatchTwoEnumKeysTest, "RTS.Weapons.SovietDirectorBatchTwo.EnumKeys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSovietDirectorBatchTwoEnumKeysTest::RunTest(const FString& Parameters)
{
	// The first value of most groups is the last one of the previous batch.
	TestEqual(TEXT("Tank_SU_100_RedSickle"), static_cast<int32>(ETankSubtype::Tank_SU_100_RedSickle), 127);
	TestEqual(TEXT("Tank_KV_2_Kletka"), static_cast<int32>(ETankSubtype::Tank_KV_2_Kletka), 128);
	TestEqual(TEXT("Tank_KV_2_Kuvalda"), static_cast<int32>(ETankSubtype::Tank_KV_2_Kuvalda), 129);
	TestEqual(TEXT("Tank_SU_76_Burdock"), static_cast<int32>(ETankSubtype::Tank_SU_76_Burdock), 130);
	TestEqual(TEXT("Tank_SU_76_Stork"), static_cast<int32>(ETankSubtype::Tank_SU_76_Stork), 131);
	TestEqual(TEXT("Tank_T28_Cheshuya"), static_cast<int32>(ETankSubtype::Tank_T28_Cheshuya), 132);
	TestEqual(TEXT("Tank_T28_Domna"), static_cast<int32>(ETankSubtype::Tank_T28_Domna), 133);
	TestEqual(TEXT("Tank_T28_Harvest_ThreeSisters"), static_cast<int32>(ETankSubtype::Tank_T28_Harvest_ThreeSisters), 134);
	TestEqual(TEXT("Tank_T28_Harvest_ColdStore"), static_cast<int32>(ETankSubtype::Tank_T28_Harvest_ColdStore), 135);
	TestEqual(TEXT("Tank_SU_122_Rezak"), static_cast<int32>(ETankSubtype::Tank_SU_122_Rezak), 136);
	TestEqual(TEXT("Tank_SU_122_Kovsh"), static_cast<int32>(ETankSubtype::Tank_SU_122_Kovsh), 137);
	TestEqual(TEXT("Tank_T26_OxTeam"), static_cast<int32>(ETankSubtype::Tank_T26_OxTeam), 138);
	TestEqual(TEXT("Tank_T26_Weevils"), static_cast<int32>(ETankSubtype::Tank_T26_Weevils), 139);
	TestEqual(TEXT("Tank_BT7_Runner"), static_cast<int32>(ETankSubtype::Tank_BT7_Runner), 140);
	TestEqual(TEXT("Tank_T70_CropDuster"), static_cast<int32>(ETankSubtype::Tank_T70_CropDuster), 141);
	TestEqual(TEXT("Tank_T70_SeedDrill"), static_cast<int32>(ETankSubtype::Tank_T70_SeedDrill), 142);
	TestEqual(TEXT("Tank_KV_1_Garden"), static_cast<int32>(ETankSubtype::Tank_KV_1_Garden), 143);
	TestEqual(TEXT("Tank_KV_1_Homestead"), static_cast<int32>(ETankSubtype::Tank_KV_1_Homestead), 144);
	TestEqual(TEXT("Tank_T34_76_Pastukh"), static_cast<int32>(ETankSubtype::Tank_T34_76_Pastukh), 145);
	TestEqual(TEXT("M_30S_122MM_Seyatel"), static_cast<int32>(EWeaponName::M_30S_122MM_Seyatel), 245);
	TestEqual(TEXT("L_10_76MM_HEAT"), static_cast<int32>(EWeaponName::L_10_76MM_HEAT), 250);
	TestEqual(TEXT("Flamm_Domna"), static_cast<int32>(EWeaponName::Flamm_Domna), 251);
	TestEqual(TEXT("ZIS_S_53_85MM_T28"), static_cast<int32>(EWeaponName::ZIS_S_53_85MM_T28), 252);
	TestEqual(TEXT("ZIS_6_107MM_ColdStore"), static_cast<int32>(EWeaponName::ZIS_6_107MM_ColdStore), 253);
	TestEqual(TEXT("Cryo_ColdStore"), static_cast<int32>(EWeaponName::Cryo_ColdStore), 254);
	TestEqual(TEXT("M_30S_122MM_Kovsh"), static_cast<int32>(EWeaponName::M_30S_122MM_Kovsh), 255);
	TestEqual(TEXT("Rezak_CuttingLaser"), static_cast<int32>(EWeaponName::Rezak_CuttingLaser), 256);
	TestEqual(TEXT("Mortar_305MM_Millstone"), static_cast<int32>(EWeaponName::Mortar_305MM_Millstone), 257);
	TestEqual(TEXT("DShK_12_7MM_Quad"), static_cast<int32>(EWeaponName::DShK_12_7MM_Quad), 258);
	TestEqual(TEXT("RifleGrenadeVolley"), static_cast<int32>(EAimAbilityType::RifleGrenadeVolley), 7);
	TestEqual(TEXT("ForgeRocketFrames"), static_cast<int32>(EAimAbilityType::ForgeRocketFrames), 8);
	TestEqual(TEXT("WeevilRelease"), static_cast<int32>(EAimAbilityType::WeevilRelease), 9);
	TestEqual(TEXT("RaisedGunMount"), static_cast<int32>(EModeAbilityType::RaisedGunMount), 4);
	TestEqual(TEXT("RadixiteSpray"), static_cast<int32>(EBehaviourAbilityType::RadixiteSpray), 30);
	TestEqual(TEXT("SowRadixiteMines"), static_cast<int32>(EBehaviourAbilityType::SowRadixiteMines), 31);
	TestEqual(TEXT("DestroyedFuelTank"), static_cast<int32>(EBehaviourIcon::DestroyedFuelTank), 97);
	TestEqual(TEXT("CryoChilled"), static_cast<int32>(EBehaviourIcon::CryoChilled), 98);
	TestEqual(TEXT("MoltenMetal"), static_cast<int32>(EBehaviourIcon::MoltenMetal), 99);
	TestEqual(TEXT("CropDusterSpray"), static_cast<int32>(EBehaviourIcon::CropDusterSpray), 100);
	TestEqual(TEXT("SeedDrillSow"), static_cast<int32>(EBehaviourIcon::SeedDrillSow), 101);
	TestEqual(TEXT("GerFlakTruckRingWall"), static_cast<int32>(EDigInType::GerFlakTruckRingWall), 8);
	TestEqual(TEXT("RusSu76Screen"), static_cast<int32>(EDigInType::RusSu76Screen), 9);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
