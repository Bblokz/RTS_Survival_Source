// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: when the roots heal and how much, and which orders they hold back.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_RootIn.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityRootInTest, "RTS.PurpleDeath.Abilities.RootIn",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPDAbilityRootInTest::RunTest(const FString& Parameters)
{
	const UPDAbility_RootIn* const Ability = GetDefault<UPDAbility_RootIn>();
	TestTrue(TEXT("It is the Root In ability"), Ability->GetAbility() == EPDAbility::RootIn);
	TestTrue(TEXT("It is a toggle"), Ability->GetTargeting() == EPDAbilityTarget::Toggle);

	TestTrue(TEXT("Rooted on the growth heals"),
	         UPDAbility_RootIn::GetDoesHeal(EPDRootInPhase::Rooted, true));
	TestFalse(TEXT("Rooted on bare ground does not"),
	          UPDAbility_RootIn::GetDoesHeal(EPDRootInPhase::Rooted, false));
	TestFalse(TEXT("Not while the roots go in"), UPDAbility_RootIn::GetDoesHeal(EPDRootInPhase::Rooting, true));
	TestFalse(TEXT("Not while they come out"), UPDAbility_RootIn::GetDoesHeal(EPDRootInPhase::Unrooting, true));
	TestFalse(TEXT("Not when free"), UPDAbility_RootIn::GetDoesHeal(EPDRootInPhase::Free, true));

	const float Step = UPDAbility_RootIn::GetHealPerStep(1000.f);
	TestTrue(TEXT("A step heals something, far from all"), Step > 0.f && Step < 100.f);
	TestEqual(TEXT("Twice the health, twice the step"), UPDAbility_RootIn::GetHealPerStep(2000.f), 2.f * Step,
	          0.01f);
	TestEqual(TEXT("No health, no step"), UPDAbility_RootIn::GetHealPerStep(-5.f), 0.f, 0.01f);

	const TConstArrayView<EAbilityID> Held = UPDAbility_RootIn::GetHeldBackOrders();
	TestTrue(TEXT("No driving"), Held.Contains(EAbilityID::IdMove));
	TestTrue(TEXT("No reversing"), Held.Contains(EAbilityID::IdReverseMove));
	TestTrue(TEXT("No turning of the hull"), Held.Contains(EAbilityID::IdRotateTowards));
	TestTrue(TEXT("No digging in"), Held.Contains(EAbilityID::IdDigIn));
	TestFalse(TEXT("It still attacks"), Held.Contains(EAbilityID::IdAttack));
	TestFalse(TEXT("It still attacks the ground"), Held.Contains(EAbilityID::IdAttackGround));
	TestFalse(TEXT("Its button stays"), Held.Contains(EAbilityID::IdPDAbility));
	TestTrue(TEXT("The card can hide them all at once"), Held.Num() <= FAbilitySuppressionSource::MaxSuppressedAbilities);
	return true;
}

#endif
