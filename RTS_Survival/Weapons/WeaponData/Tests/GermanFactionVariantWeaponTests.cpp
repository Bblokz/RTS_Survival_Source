// Copyright (C) Bas Blokzijl - All rights reserved.

// Pins the weapon names of the Strike and Breakthrough variants, whose numbers Blueprints and saves store, and checks
// their weapon data against the variant plans.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Weapons/WeaponData/GermanFactionVariants/GermanFactionVariantWeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponNameConversion.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

namespace GermanFactionVariantWeaponTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr int32 PlayerOne = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float Tolerance = 0.01f;

	struct FExpectedWeapon
	{
		EWeaponName Name;
		int32 EnumValue;
		int32 MagCapacity;
	};

	const TArray<FExpectedWeapon>& GetExpectedWeapons()
	{
		static const TArray<FExpectedWeapon> Weapons = {
			{EWeaponName::Rocket_210MM_Trommel, 260, 5},
			{EWeaponName::Rocket_320MM_Donnerkorb, 261, 6},
			{EWeaponName::Rocket_320MM_WespeRack, 262, 8},
			{EWeaponName::E25_Howitzer_150MM_HE, 263, 1},
			{EWeaponName::Mortar_120MM_Jaguar, 264, 1},
			{EWeaponName::LeFH_18_105MM_Sdkfz251, 265, 1},
			{EWeaponName::Rocket_80MM_Katzenwurf, 266, 18},
			{EWeaponName::Rocket_300MM_Drilling, 267, 3},
			{EWeaponName::Rocket_73MM_Foehn, 268, 40},
			{EWeaponName::Fasswerfer_FuelDrum, 269, 1},
			{EWeaponName::ThermalProjector_Infernus, 270, 0},
			{EWeaponName::Sprayer_Infernus, 271, 0}
		};
		return Weapons;
	}

	const FWeaponData* FindWeapon(const EWeaponName WeaponName)
	{
		// The constructor of the game state fills every weapon map, so its defaults need no world.
		ACPPGameState* const GameState = GetMutableDefault<ACPPGameState>();
		return GameState ? GameState->GetWeaponDataOfPlayer(PlayerOne, WeaponName) : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGermanFactionVariantWeaponRegistrationTest,
	"RTS.Weapons.GermanFactionVariants.Registration", GermanFactionVariantWeaponTestsPrivate::TestFlags)

bool FGermanFactionVariantWeaponRegistrationTest::RunTest(const FString& Parameters)
{
	using namespace GermanFactionVariantWeaponTestsPrivate;
	ACPPGameState* const GameState = GetMutableDefault<ACPPGameState>();
	if (not TestNotNull(TEXT("Game state defaults"), GameState))
	{
		return false;
	}
	for (const FExpectedWeapon& Expected : GetExpectedWeapons())
	{
		const FString Name = Global_GetWeaponEnumAsString(Expected.Name);
		TestEqual(*(Name + TEXT(" number")), static_cast<int32>(Expected.Name), Expected.EnumValue);
		TestNotEqual(*(Name + TEXT(" display name")), Global_GetWeaponDisplayName(Expected.Name),
		             FString(TEXT("NoWpTranslation")));
		TestEqual(*(Name + TEXT(" Blueprint name resolves")),
		          Global_GetWeaponNameFromFName(Global_GetWeaponNameAsFName(Expected.Name)), Expected.Name);

		const FWeaponData* const Data = GameState->GetWeaponDataOfPlayer(PlayerOne, Expected.Name);
		if (not TestNotNull(*(Name + TEXT(" player data")), Data))
		{
			continue;
		}
		TestNotNull(*(Name + TEXT(" enemy data")), GameState->GetWeaponDataOfPlayer(EnemyPlayer, Expected.Name));
		TestEqual(*(Name + TEXT(" names itself")), Data->WeaponName, Expected.Name);
		TestTrue(*(Name + TEXT(" shell in its list")), Data->ShellTypes.Contains(Data->ShellType));
		TestTrue(*(Name + TEXT(" has range, damage and reload")),
		         Data->Range > 0.f && Data->BaseDamage > 0.f && Data->ReloadSpeed > 0.f);
		// Flame weapons keep the magazine of their source.
		if (Expected.MagCapacity > 0)
		{
			TestEqual(*(Name + TEXT(" magazine")), Data->MagCapacity, Expected.MagCapacity);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGermanFactionVariantWeaponStatsTest,
	"RTS.Weapons.GermanFactionVariants.KeyStats", GermanFactionVariantWeaponTestsPrivate::TestFlags)

bool FGermanFactionVariantWeaponStatsTest::RunTest(const FString& Parameters)
{
	using namespace GermanFactionVariantWeaponTestsPrivate;
	const FWeaponData* const Trommel = FindWeapon(EWeaponName::Rocket_210MM_Trommel);
	const FWeaponData* const Moerser = FindWeapon(EWeaponName::Morser_18_210MM_TW);
	const FWeaponData* const Donnerkorb = FindWeapon(EWeaponName::Rocket_320MM_Donnerkorb);
	const FWeaponData* const WespeRack = FindWeapon(EWeaponName::Rocket_320MM_WespeRack);
	const FWeaponData* const Drilling = FindWeapon(EWeaponName::Rocket_300MM_Drilling);
	const FWeaponData* const Rw61 = FindWeapon(EWeaponName::RW61_Mortar_380MM);
	const FWeaponData* const Drum = FindWeapon(EWeaponName::Fasswerfer_FuelDrum);
	const FWeaponData* const Projector = FindWeapon(EWeaponName::ThermalProjector_Infernus);
	const FWeaponData* const FlammIs3 = FindWeapon(EWeaponName::FlammIS3);
	const FWeaponData* const Sprayer = FindWeapon(EWeaponName::Sprayer_Infernus);
	if (not Trommel || not Moerser || not Donnerkorb || not WespeRack || not Drilling || not Rw61 || not Drum
		|| not Projector || not FlammIs3 || not Sprayer)
	{
		AddError(TEXT("A weapon entry is missing."));
		return false;
	}
	TestEqual(TEXT("Trommel hits like the 21 cm Moerser"), Trommel->BaseDamage, Moerser->BaseDamage, Tolerance);
	TestEqual(TEXT("Wespe rack rocket is the Donnerkorb rocket"), WespeRack->BaseDamage, Donnerkorb->BaseDamage,
	          Tolerance);
	TestEqual(TEXT("Drilling warhead in RW61 shells"), Drilling->BaseDamage,
	          Rw61->BaseDamage * GermanFactionVariantWeapons::DrillingWarheadInRw61Shells, Tolerance);

	TestEqual(TEXT("Drum fire radius"), Drum->GroundFire.RadiusCm, 550.f, Tolerance);
	TestEqual(TEXT("Drum fire duration"), Drum->GroundFire.DurationSeconds, 12.f, Tolerance);
	TestEqual(TEXT("Drum fire damage"), Drum->GroundFire.DamagePerSecond, 28.f, Tolerance);
	TestEqual(TEXT("Thermal projector as the IS-3 flame gun"), Projector->BaseDamage, FlammIs3->BaseDamage, Tolerance);
	TestEqual(TEXT("Thermal projector fire radius"), Projector->GroundFire.RadiusCm, 300.f, Tolerance);
	// Existing flame guns must not start to burn the ground.
	TestTrue(TEXT("IS-3 flame gun leaves no ground fire"), FlammIs3->GroundFire.DurationSeconds <= 0.f);
	TestTrue(TEXT("Sprayers leave no ground fire"), Sprayer->GroundFire.DurationSeconds <= 0.f);
	return true;
}

#endif
