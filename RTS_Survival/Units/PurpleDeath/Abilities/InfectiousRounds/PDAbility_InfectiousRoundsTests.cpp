// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: who gets up, and into which place.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_InfectiousRounds.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskSoldier.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityInfectiousRoundsTest, "RTS.PurpleDeath.Abilities.InfectiousRounds",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPDAbilityInfectiousRoundsTest::RunTest(const FString& Parameters)
{
	const UPDAbility_InfectiousRounds* const Ability = GetDefault<UPDAbility_InfectiousRounds>();
	TestTrue(TEXT("It is the Infectious Rounds ability"), Ability->GetAbility() == EPDAbility::InfectiousRounds);
	TestTrue(TEXT("It happens at once"), Ability->GetTargeting() == EPDAbilityTarget::Instant);
	TestTrue(TEXT("The rounds run out before the next use"),
	         Ability->GetCooldownSeconds() > UPDAbility_InfectiousRounds::GetWindowSeconds());
	TestTrue(TEXT("He lies for a moment first"), UPDAbility_InfectiousRounds::GetRiseDelaySeconds() > 0.f);

	FPDInfectiousVictim Soldier;
	Soldier.bIsSoldier = true;
	Soldier.bIsDead = true;
	Soldier.bIsHuman = true;
	Soldier.bIsHostile = true;
	TestTrue(TEXT("A dead enemy soldier gets up"), UPDAbility_InfectiousRounds::GetCanRise(Soldier));

	const auto TestStaysDown = [this, &Soldier](const TCHAR* What, bool FPDInfectiousVictim::* Flag)
	{
		FPDInfectiousVictim Other = Soldier;
		Other.*Flag = not (Other.*Flag);
		TestFalse(What, UPDAbility_InfectiousRounds::GetCanRise(Other));
	};
	TestStaysDown(TEXT("Not a vehicle or a building"), &FPDInfectiousVictim::bIsSoldier);
	TestStaysDown(TEXT("Not one who still lives"), &FPDInfectiousVictim::bIsDead);
	TestStaysDown(TEXT("Not a creature"), &FPDInfectiousVictim::bIsHuman);
	TestStaysDown(TEXT("Not one of the growth"), &FPDInfectiousVictim::bIsOfGrowth);
	TestStaysDown(TEXT("Not a friend or a neutral"), &FPDInfectiousVictim::bIsHostile);
	TestStaysDown(TEXT("Not a short-lived unit"), &FPDInfectiousVictim::bIsShortLived);
	TestStaysDown(TEXT("Not a bailed-out crew"), &FPDInfectiousVictim::bIsEscapedCrew);
	TestStaysDown(TEXT("Not inside a vehicle"), &FPDInfectiousVictim::bIsInsideVehicle);

	// Stand-ins for the soldier classes of a squad: two husk kinds and two that are no husk.
	UClass* const HuskBase = APDHuskSoldier::StaticClass();
	UClass* const Living = ASquadUnit::StaticClass();
	UClass* const Creature = APDCrawler::StaticClass();
	const TArray<UClass*> NoneTaken;

	TestNull(TEXT("A full squad has no place"),
	         UPDAbility_InfectiousRounds::ChooseRisingClass({}, NoneTaken, HuskBase));
	TestTrue(TEXT("A lost husk leaves a place"),
	         UPDAbility_InfectiousRounds::ChooseRisingClass({HuskBase}, NoneTaken, HuskBase) == HuskBase);
	TestNull(TEXT("Only husks are raised"),
	         UPDAbility_InfectiousRounds::ChooseRisingClass({Living, Creature}, NoneTaken, HuskBase));
	TestTrue(TEXT("A husk is found behind others"),
	         UPDAbility_InfectiousRounds::ChooseRisingClass({Living, HuskBase}, NoneTaken, HuskBase) == HuskBase);
	const TArray<UClass*> OneTaken = {HuskBase};
	TestNull(TEXT("A body that is getting up holds the only place"),
	         UPDAbility_InfectiousRounds::ChooseRisingClass({HuskBase}, OneTaken, HuskBase));
	TestTrue(TEXT("It holds one place, not all of them"),
	         UPDAbility_InfectiousRounds::ChooseRisingClass({HuskBase, HuskBase}, OneTaken, HuskBase) == HuskBase);
	return true;
}

#endif
