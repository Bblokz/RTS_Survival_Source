// Copyright (C) Bas Blokzijl - All rights reserved.
// Settle without a map: what the bank does to whom, when its swarms come out and how it fades.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_Settle.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilitySettleTest, "RTS.PurpleDeath.Abilities.Settle",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPDAbilitySettleTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilitySettleRules;
	const UPDAbility_Settle* const Ability = GetDefault<UPDAbility_Settle>();
	TestTrue(TEXT("It is Settle, at once"), Ability->GetAbility() == EPDAbility::Settle
	         && Ability->GetTargeting() == EPDAbilityTarget::Instant);
	TestTrue(TEXT("One bank at a time"), GetBankSeconds() < GetCooldownSeconds());

	TestTrue(TEXT("Spicules hurt soldiers more than vehicles"),
	         GetDamagePerSecond(true, false) > GetDamagePerSecond(false, true) && GetDamagePerSecond(false, true) > 0.f);
	TestEqual(TEXT("Buildings are left alone"), GetDamagePerSecond(false, false), 0.f);

	TestEqual(TEXT("Two swarms"), NumSwarms, 2);
	TestTrue(TEXT("The swarms come one after the other, while the bank is there"),
	         GetSwarmSeconds(0) > 0.f && GetSwarmSeconds(1) > GetSwarmSeconds(0) && GetSwarmSeconds(1) < GetBankSeconds());
	TestTrue(TEXT("Tag of the small swarms"), GetSmallSwarmTag() == FName(TEXT("PDSmallSwarm")));

	TestEqual(TEXT("It starts full"), GetShareWanted(0.f), 1.f);
	TestEqual(TEXT("It ends empty"), GetShareWanted(GetBankSeconds()), 0.f);
	constexpr float Frame = 1.f / 60.f;
	float Share = 1.f;
	float MostLost = 0.f;
	for (float Age = 0.f; Age <= GetBankSeconds(); Age += Frame)
	{
		const float Next = StepShare(Share, Age);
		MostLost = FMath::Max(MostLost, Share - Next);
		Share = Next;
	}
	TestTrue(TEXT("It never loses so much at once that it glows"), MostLost < 0.01f);
	TestTrue(TEXT("It has thinned out when it goes"), Share < 0.05f);
	return true;
}

#endif
