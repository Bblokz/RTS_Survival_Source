// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: the charge, who counts, and who gets the ability.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "PDAbility_Replicate.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDSwarm.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityReplicateTest, "RTS.PurpleDeath.Abilities.Replicate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPDAbilityReplicateTest::RunTest(const FString& Parameters)
{
	const int32 Full = UPDAbility_Replicate::GetChargeNeeded();
	TestFalse(TEXT("It starts empty"), UPDAbility_Replicate::GetIsFull(0));
	TestFalse(TEXT("One short is not full"), UPDAbility_Replicate::GetIsFull(Full - 1));
	TestTrue(TEXT("Full is full"), UPDAbility_Replicate::GetIsFull(Full));

	const int32 Soldier = UPDAbility_Replicate::AddCharge(0, EPDReplicateVictim::Soldier);
	const int32 Structure = UPDAbility_Replicate::AddCharge(0, EPDReplicateVictim::Structure);
	const int32 Vehicle = UPDAbility_Replicate::AddCharge(0, EPDReplicateVictim::Vehicle);
	TestTrue(TEXT("A soldier gives charge"), Soldier > 0);
	TestTrue(TEXT("A structure gives more"), Structure > Soldier);
	TestTrue(TEXT("A vehicle gives most"), Vehicle > Structure);
	TestEqual(TEXT("Nothing gives nothing"), UPDAbility_Replicate::AddCharge(2, EPDReplicateVictim::Nothing), 2);
	TestEqual(TEXT("It never goes over full"),
	          UPDAbility_Replicate::AddCharge(Full - 1, EPDReplicateVictim::Vehicle), Full);

	TestFalse(TEXT("A unit that stays is no copy"), UPDAbility_Replicate::GetIsCopyFrom(0.f, false));
	TestTrue(TEXT("A short-lived unit is one"), UPDAbility_Replicate::GetIsCopyFrom(12.f, false));
	TestTrue(TEXT("A tagged unit is one"), UPDAbility_Replicate::GetIsCopyFrom(0.f, true));

	bool bIsRegistered = false;
	for (const FPDAbilityRegistration& Registration : FPDAbilityRegistrar::GetAll())
	{
		if (Registration.ComponentClass() != UPDAbility_Replicate::StaticClass())
		{
			continue;
		}
		bIsRegistered = true;
		TestTrue(TEXT("The Purple Swarm gets it"), Registration.Matches(*GetDefault<APDPurpleSwarm>()));
		TestFalse(TEXT("The Rust Swarm does not"), Registration.Matches(*GetDefault<APDRustSwarm>()));
	}
	TestTrue(TEXT("It is registered"), bIsRegistered);
	return true;
}

#endif
