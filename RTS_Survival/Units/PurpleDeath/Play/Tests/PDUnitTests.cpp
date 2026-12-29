// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: the tables hold the units, the plates close round the hull, and the growth knows its own.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevourVehicles.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponNameConversion.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

namespace PDUnitTestsPrivate
{
	constexpr float Exact = 0.01f;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	ACPPGameState* GetTables()
	{
		// The constructor of the game state fills every table, so its defaults need no world.
		return GetMutableDefault<ACPPGameState>();
	}

	/** @return Armour of the first plate that holds the place, or -1 when no plate does. */
	float FindArmorAt(const TArray<FArmorSettings>& Plates, const FVector& Place)
	{
		const FArmorSettings* const Plate = Plates.FindByPredicate([&Place](const FArmorSettings& Candidate)
		{
			return Candidate.ArmorBox.IsInsideOrOn(Place);
		});
		return Plate != nullptr ? Plate->ArmorValue : -1.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDUnitTablesTest, "RTS.PurpleDeath.Units.Tables", PDUnitTestsPrivate::Flags)

bool FPDUnitTablesTest::RunTest(const FString& Parameters)
{
	using namespace PDUnitTestsPrivate;
	ACPPGameState* const Tables = GetTables();
	for (const int32 Player : {1, 2})
	{
		const FTankData Ram = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PD_Ram);
		const FTankData Jagdpanzer = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PzIV_70);
		TestTrue(TEXT("Ram: more health than a Jagdpanzer IV/70, less than a quarter more"),
		         Ram.MaxHealth > Jagdpanzer.MaxHealth && Ram.MaxHealth < Jagdpanzer.MaxHealth * 1.25f);
		TestEqual(TEXT("Ram speed"), Ram.VehicleMaxSpeedKmh, PDUnitNumbers::Ram::MaxSpeedKmh, Exact);
		const FTankData Walker = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PD_QuillWalker);
		const FTankData Marder = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_Marder);
		TestEqual(TEXT("Quill Walker health as a Marder"), Walker.MaxHealth, Marder.MaxHealth, Exact);
		const FSquadData Pack = Tables->GetSquadDataOfPlayer(Player, ESquadSubtype::Squad_PD_Crawlers);
		TestEqual(TEXT("Crawler health"), Pack.MaxHealth, PDUnitNumbers::Crawler::MaxHealth, Exact);
		TestEqual(TEXT("Crawler speed"), Pack.MaxWalkSpeedCms, PDUnitNumbers::Crawler::WalkSpeedCms, Exact);
	}
	TestTrue(TEXT("Every name the units use for a weapon is a weapon"),
	         Global_GetWeaponNameFromFName(TEXT("PD_Quill")) == EWeaponName::PD_Quill
	         && Global_GetWeaponNameFromFName(TEXT("PD_RamDrill")) == EWeaponName::PD_RamDrill
	         && Global_GetWeaponNameFromFName(TEXT("PD_CrawlerSting")) == EWeaponName::PD_CrawlerSting);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDUnitWeaponsTest, "RTS.PurpleDeath.Units.Weapons", PDUnitTestsPrivate::Flags)

bool FPDUnitWeaponsTest::RunTest(const FString& Parameters)
{
	using namespace PDUnitTestsPrivate;
	ACPPGameState* const Tables = GetTables();
	for (const int32 Player : {1, 2})
	{
		const FWeaponData* const Sting = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_CrawlerSting);
		const FWeaponData* const Drill = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_RamDrill);
		const FWeaponData* const Quill = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_Quill);
		const FWeaponData* const Pak = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::Pak40_3_L46_75MM);
		if (not Sting || not Drill || not Quill || not Pak)
		{
			AddError(FString::Printf(TEXT("A weapon is missing for player %d"), Player));
			return false;
		}
		TestTrue(TEXT("A Crawler's sting goes through no tank, not even the rear of the softest new unit"),
		         Sting->ArmorPen < PDUnitNumbers::QuillWalker::ArmorRear);
		TestTrue(TEXT("The sting has to touch"), Sting->Range < 300.f);
		TestTrue(TEXT("The drill goes through its own kind's front"), Drill->ArmorPen > PDUnitNumbers::Ram::ArmorFront);
		TestTrue(TEXT("The quill reaches further and hits harder than a Pak 40"),
		         Quill->Range > Pak->Range && Quill->BaseDamage > Pak->BaseDamage && Quill->ArmorPen > Pak->ArmorPen);
		TestTrue(TEXT("and takes longer for the next shot"), Quill->ReloadSpeed > Pak->ReloadSpeed);
		TestTrue(TEXT("The quill can fire at all"), Quill->Range > PDUnitNumbers::QuillWalker::QuillMinimumRangeCm);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDUnitPlatesTest, "RTS.PurpleDeath.Units.Plates", PDUnitTestsPrivate::Flags)

bool FPDUnitPlatesTest::RunTest(const FString& Parameters)
{
	using namespace PDUnitTestsPrivate;
	const FBox Box(FVector(-300.f, -150.f, 20.f), FVector(250.f, 150.f, 220.f));
	const FPDHull Hull{ETankSubtype::Tank_PD_Ram, 110.f, 45.f, 18.f};
	const TArray<FArmorSettings> Plates = PDVehicleArmor::MakePlates(Box, Hull);
	TestEqual(TEXT("bow"), FindArmorAt(Plates, FVector(250.f, 0.f, 100.f)), Hull.ArmorFront, Exact);
	TestEqual(TEXT("stern"), FindArmorAt(Plates, FVector(-300.f, 0.f, 100.f)), Hull.ArmorRear, Exact);
	TestEqual(TEXT("left"), FindArmorAt(Plates, FVector(0.f, -150.f, 100.f)), Hull.ArmorSide, Exact);
	TestEqual(TEXT("right"), FindArmorAt(Plates, FVector(0.f, 150.f, 100.f)), Hull.ArmorSide, Exact);
	constexpr int32 Steps = 10;
	int32 NumOpen = 0;
	for (int32 X = 0; X <= Steps; ++X)
	{
		for (int32 Y = 0; Y <= Steps; ++Y)
		{
			for (int32 Z = 0; Z <= Steps; ++Z)
			{
				const FVector Share(float(X) / Steps, float(Y) / Steps, float(Z) / Steps);
				NumOpen += FindArmorAt(Plates, Box.Min + Share * Box.GetSize()) < 0.f ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("places of the hull without a plate"), NumOpen, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDUnitOfGrowthTest, "RTS.PurpleDeath.Units.OfGrowth", PDUnitTestsPrivate::Flags)

bool FPDUnitOfGrowthTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Crawler"), PDUnits::GetIsOfGrowth(GetDefault<APDCrawler>()));
	TestTrue(TEXT("Pack"), PDUnits::GetIsOfGrowth(GetDefault<APDCrawlerSquad>()));
	TestTrue(TEXT("Ram"), PDUnits::GetIsOfGrowth(GetDefault<APDRam>()));
	TestTrue(TEXT("Quill Walker"), PDUnits::GetIsOfGrowth(GetDefault<APDQuillWalker>()));
	TestFalse(TEXT("Soldier"), PDUnits::GetIsOfGrowth(GetDefault<ASquadUnit>()));
	TestFalse(TEXT("Tank"), PDUnits::GetIsOfGrowth(GetDefault<ATrackedTankMaster>()));
	TestFalse(TEXT("Nothing"), PDUnits::GetIsOfGrowth(nullptr));
	TestFalse(TEXT("The cover never takes a Ram"),
	          FPurpleDeathDevourVehicles::GetSize(*GetDefault<APDRam>()).IsSet());
	TestTrue(TEXT("It still takes a tank"),
	         FPurpleDeathDevourVehicles::GetSize(*GetDefault<ATrackedTankMaster>()).IsSet());
	return true;
}

#endif
