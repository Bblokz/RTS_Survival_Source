// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the Horten Ho 229 C++: the MK108_30MM_Horten weapon entry (enum key, names, stored values relative to the
// other aircraft guns) and the Aircraft_Horten229 unit data.
// Guarded by WITH_DEV_AUTOMATION_TESTS only (no WITH_EDITOR) so the Development game target compiles it too.
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponNameConversion.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

namespace HortenWeaponTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr int32 PlayerOne = 1;
	constexpr float Tolerance = 0.01f;

	/** The game state CDO: its constructor fills every unit and weapon data map, no world needed. */
	ACPPGameState* GetGameStateDefaults()
	{
		return GetMutableDefault<ACPPGameState>();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHortenMk108WeaponDataTest,
	"RTS.Weapons.Aircraft.HortenMk108WeaponData",
	HortenWeaponTestsPrivate::TestFlags)

bool FHortenMk108WeaponDataTest::RunTest(const FString& Parameters)
{
	using namespace HortenWeaponTestsPrivate;
	ACPPGameState* GameState = GetGameStateDefaults();
	if (not TestNotNull(TEXT("Game state defaults"), GameState))
	{
		return false;
	}
	const FWeaponData* Mk108 = GameState->GetWeaponDataOfPlayer(PlayerOne, EWeaponName::MK108_30MM_Horten);
	const FWeaponData* Mg151 = GameState->GetWeaponDataOfPlayer(PlayerOne, EWeaponName::MG_151);
	if (not TestNotNull(TEXT("MK 108 weapon data"), Mk108) || not TestNotNull(TEXT("MG 151 weapon data"), Mg151))
	{
		return false;
	}

	// Saved Blueprint values are names, but the enum is append-only: the key must not move.
	TestEqual(TEXT("MK 108 enum key"), static_cast<int32>(EWeaponName::MK108_30MM_Horten), 228);
	TestEqual(TEXT("Display name"), Global_GetWeaponDisplayName(EWeaponName::MK108_30MM_Horten),
	          FString(TEXT("MK 108")));
	TestEqual(TEXT("Enum string"), Global_GetWeaponEnumAsString(EWeaponName::MK108_30MM_Horten),
	          FString(TEXT("MK108_30MM_Horten")));
	TestEqual(TEXT("Blueprint FName resolves"),
	          static_cast<int32>(Global_GetWeaponNameFromFName(FName(TEXT("MK108_30MM_Horten")))),
	          static_cast<int32>(EWeaponName::MK108_30MM_Horten));

	TestEqual(TEXT("Calibre"), Mk108->WeaponCalibre, 30.f, Tolerance);
	TestEqual(TEXT("Aircraft gun range"), Mk108->Range,
	          static_cast<float>(DeveloperSettings::GameBalance::Ranges::AircraftSmallArmsRange), Tolerance);
	TestTrue(TEXT("Hits harder than the MG 151"), Mk108->BaseDamage > Mg151->BaseDamage);
	// One strafing run must kill a T-34 from any side: the thickest plate a dive meets is the 94 mm turret front, and
	// the steep hits on the hull need as much again for their angle.
	TestTrue(TEXT("Goes through a T-34 at the end of its reach"), Mk108->ArmorPenMaxRange >= 130.f);
	TestTrue(TEXT("A run's fire fits in the magazine at 10 volleys a second"), Mk108->MagCapacity >= 40);
	TestTrue(TEXT("Smaller magazine than the MG 151"), Mk108->MagCapacity < Mg151->MagCapacity);
	TestTrue(TEXT("Is the tank killer cannon"),
	         UWeaponStateAircraftStrafeGun::GetIsTankKillerCannon(EWeaponName::MK108_30MM_Horten));
	TestFalse(TEXT("The MG 151 keeps its own fire"),
	          UWeaponStateAircraftStrafeGun::GetIsTankKillerCannon(EWeaponName::MG_151));
	TestTrue(TEXT("Slower shell than the MG 151"), Mk108->ProjectileMovementSpeed < Mg151->ProjectileMovementSpeed);
	TestTrue(TEXT("AP loaded by default"), Mk108->ShellType == EWeaponShellType::Shell_AP);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIl2WeaponDataTest,
	"RTS.Weapons.Aircraft.Il2WeaponData",
	HortenWeaponTestsPrivate::TestFlags)

bool FIl2WeaponDataTest::RunTest(const FString& Parameters)
{
	using namespace HortenWeaponTestsPrivate;
	ACPPGameState* GameState = GetGameStateDefaults();
	const FWeaponData* Vya23 = GameState->GetWeaponDataOfPlayer(PlayerOne, EWeaponName::VYa_23MM_Il2);
	const FWeaponData* Rs132 = GameState->GetWeaponDataOfPlayer(PlayerOne, EWeaponName::RS132_132MM_Il2);
	const FTankKillerCannon* const Cannon = UWeaponStateAircraftStrafeGun::FindTankKillerCannon(EWeaponName::VYa_23MM_Il2);
	const FTankKillerCannon* const Mk108 = UWeaponStateAircraftStrafeGun::FindTankKillerCannon(
		EWeaponName::MK108_30MM_Horten);
	if (not TestNotNull(TEXT("VYa-23 weapon data"), Vya23) || not TestNotNull(TEXT("RS-132 weapon data"), Rs132)
		|| not TestNotNull(TEXT("VYa-23 is a tank killer cannon"), Cannon) || not TestNotNull(TEXT("MK 108 too"), Mk108))
	{
		return false;
	}
	TestTrue(TEXT("The VYa-23 hits vehicles less hard than the MK 108"), Cannon->VehicleDamageMlt < Mk108->VehicleDamageMlt);
	TestTrue(TEXT("The Il-2 turns back at once"), Cannon->bReturnsAtOnce);
	TestFalse(TEXT("The Ho 229 hunts after its run"), Mk108->bReturnsAtOnce);
	TestEqual(TEXT("Rocket display name"), Global_GetWeaponDisplayName(EWeaponName::RS132_132MM_Il2),
	          FString(TEXT("RS-132 Rockets")));
	TestEqual(TEXT("Rocket enum string"), Global_GetWeaponEnumAsString(EWeaponName::RS132_132MM_Il2),
	          FString(TEXT("RS132_132MM_Il2")));
	TestEqual(TEXT("Rocket Blueprint FName resolves"),
	          static_cast<int32>(Global_GetWeaponNameFromFName(FName(TEXT("RS132_132MM_Il2")))),
	          static_cast<int32>(EWeaponName::RS132_132MM_Il2));
	// Dives come in at 23 degrees or steeper: that is 89 mm of the Tiger's 82 mm side.
	TestTrue(TEXT("Rockets do not go through a Tiger's side from a dive"),
	         Rs132->ArmorPen < 82.f / FMath::Cos(FMath::DegreesToRadians(23.f)));
	TestTrue(TEXT("Rockets go through a Panzer IV's front"), Rs132->ArmorPen > 80.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHortenAircraftDataTest,
	"RTS.Units.Aircraft.HortenAircraftData",
	HortenWeaponTestsPrivate::TestFlags)

bool FHortenAircraftDataTest::RunTest(const FString& Parameters)
{
	using namespace HortenWeaponTestsPrivate;
	ACPPGameState* GameState = GetGameStateDefaults();
	if (not TestNotNull(TEXT("Game state defaults"), GameState))
	{
		return false;
	}
	const FAircraftData HortenData = GameState->GetAircraftDataOfPlayer(EAircraftSubtype::Aircraft_Horten229, PlayerOne);
	TestTrue(TEXT("Has health"), HortenData.MaxHealth > 0.f);
	TestTrue(TEXT("Has abilities"), HortenData.Abilities.Num() > 0);
	return true;
}

#endif
