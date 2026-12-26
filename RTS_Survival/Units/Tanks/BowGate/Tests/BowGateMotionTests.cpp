// Copyright (C) Bas Blokzijl - All rights reserved.

// The rise and fall of a bow gate: its armour counts only at the top, and an order may go on only when it lies flat.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/Tanks/BowGate/BowGateMotion.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowGateMotionTest, "RTS.Units.BreakthroughVariants.BowGateMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBowGateMotionTest::RunTest(const FString& Parameters)
{
	constexpr float RaiseSeconds = 0.6f;
	constexpr float LowerSeconds = 0.5f;
	FBowGateMotion Gate;
	TestTrue(TEXT("Starts down"), Gate.GetIsDown());
	TestFalse(TEXT("Starts at rest"), Gate.GetIsMoving());

	Gate.SetWantsUp(true);
	Gate.Advance(0.3f, RaiseSeconds, LowerSeconds);
	TestEqual(TEXT("Half way up after half the time"), Gate.GetAlpha(), 0.5f, 0.01f);
	TestFalse(TEXT("No armour on the way up"), Gate.GetIsArmorUp());
	TestFalse(TEXT("Half way is not down"), Gate.GetIsDown());
	Gate.Advance(0.4f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("Armour at the top"), Gate.GetIsArmorUp());
	TestFalse(TEXT("At rest at the top"), Gate.GetIsMoving());

	Gate.SetWantsUp(false);
	TestFalse(TEXT("No armour from the moment it has to come down"), Gate.GetIsArmorUp());
	Gate.Advance(0.25f, RaiseSeconds, LowerSeconds);
	TestEqual(TEXT("Half way down after half the time"), Gate.GetAlpha(), 0.5f, 0.01f);

	Gate.SetWantsUp(true);
	Gate.Advance(0.1f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("Turns round on the way"), Gate.GetAlpha() > 0.5f);

	Gate.SetWantsUp(false);
	Gate.Advance(5.f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("Down after a long frame"), Gate.GetIsDown());

	Gate.SetWantsUp(true);
	Gate.Advance(0.1f, 0.f, 0.f);
	TestTrue(TEXT("No division by zero with empty times"), Gate.GetIsArmorUp());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
