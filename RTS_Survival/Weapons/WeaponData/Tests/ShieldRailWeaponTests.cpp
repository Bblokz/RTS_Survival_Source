// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Weapons/WeaponData/ShieldRail/ShieldRailWeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

namespace ShieldRailWeaponTestsPrivate
{
	constexpr float Tolerance = 0.01f;

	const FWeaponData* FindWeapon(const int32 Player, const EWeaponName WeaponName)
	{
		// The constructor of the game state fills every weapon map, so its defaults need no world.
		ACPPGameState* const GameState = GetMutableDefault<ACPPGameState>();
		return GameState ? GameState->GetWeaponDataOfPlayer(Player, WeaponName) : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShieldRailWeaponNumbersTest, "RTS.ShieldRail.Weapons.Numbers",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FShieldRailWeaponNumbersTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailWeaponTestsPrivate;
	for (const int32 Player : {1, 2})
	{
		const FWeaponData* const TurretGun = FindWeapon(Player, EWeaponName::Rail_180MM);
		const FWeaponData* const B4 = FindWeapon(Player, EWeaponName::B4_203MM_Pit);
		const FWeaponData* const Rockets = FindWeapon(Player, EWeaponName::Rail_Katyusha_M13);
		const FWeaponData* const Barrel = FindWeapon(Player, EWeaponName::Rail_FireBarrel);
		if (not TurretGun || not B4 || not Rockets || not Barrel)
		{
			AddError(FString::Printf(TEXT("A rail weapon is missing for player %d"), Player));
			return false;
		}
		TestEqual(TEXT("Turret gun calibre"), TurretGun->WeaponCalibre, 180.f, Tolerance);
		TestEqual(TEXT("Turret gun rounds, one per barrel"), TurretGun->MagCapacity, 2);
		TestEqual(TEXT("Turret gun reload"), TurretGun->ReloadSpeed, 10.f, Tolerance);
		TestEqual(TEXT("Turret gun has medium artillery range"), TurretGun->Range,
		          DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange, Tolerance);
		TestTrue(TEXT("A turret round hits hard, but less than the 203 mm"),
		         TurretGun->BaseDamage > B4->BaseDamage * 0.5f && TurretGun->BaseDamage < B4->BaseDamage);
		TestEqual(TEXT("Rockets of the turret"), Rockets->MagCapacity, 48);
		TestEqual(TEXT("Barrels in one throw"), Barrel->MagCapacity, 4);
		TestEqual(TEXT("Barrel thrower reload"), Barrel->ReloadSpeed, 10.f, Tolerance);
		TestTrue(TEXT("Barrels leave the ground burning"),
		         Barrel->GroundFire.DurationSeconds > 0.f && Barrel->GroundFire.DamagePerSecond > 0.f);
	}
	return true;
}

#endif
