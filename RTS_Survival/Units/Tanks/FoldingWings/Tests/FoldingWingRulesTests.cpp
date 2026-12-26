// Copyright (C) Bas Blokzijl - All rights reserved.

// Spades of a railgun: they must never go out again while an order waits for them to come in.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/FoldingWingRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFoldingWingRulesTest, "RTS.Units.BreakthroughVariants.FoldingWingRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FFoldingWingRulesTest::RunTest(const FString& Parameters)
{
	using namespace FoldingWingRules;
	constexpr float Needed = 1.f;
	TestTrue(TEXT("Out after standing still"), GetMayBeOpen(1.f, Needed, false, EAbilityID::IdIdle));
	TestTrue(TEXT("Out while attacking"), GetMayBeOpen(2.f, Needed, false, EAbilityID::IdAttack));
	TestFalse(TEXT("Not too soon"), GetMayBeOpen(0.75f, Needed, false, EAbilityID::IdIdle));
	TestFalse(TEXT("Never while moving, also without a wait"), GetMayBeOpen(0.f, 0.f, false, EAbilityID::IdIdle));
	TestFalse(TEXT("Stays in while an order waits"), GetMayBeOpen(9.f, Needed, true, EAbilityID::IdIdle));
	for (const EAbilityID DriveOrder : {EAbilityID::IdMove, EAbilityID::IdPatrol, EAbilityID::IdReverseMove})
	{
		TestFalse(TEXT("Stays in while a drive order runs"), GetMayBeOpen(9.f, Needed, false, DriveOrder));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
