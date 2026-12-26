// Copyright (C) Bas Blokzijl - All rights reserved.

// Searchlight shutters open for a target, wait a while for the next one and close again.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Weapons/Turret/SearchlightShutters/SearchlightShutterMotion.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSearchlightShutterMotionTest,
	"RTS.Units.BreakthroughVariants.SearchlightShutterMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSearchlightShutterMotionTest::RunTest(const FString& Parameters)
{
	constexpr float MoveSeconds = 0.45f;
	constexpr float StayOpenSeconds = 4.f;
	constexpr float IdleStep = 0.2f;
	constexpr float Frame = 0.05f;
	FSearchlightShutterMotion Shutters;
	TestFalse(TEXT("Nothing moves without a target"), Shutters.Advance(false, IdleStep, MoveSeconds, StayOpenSeconds));
	TestEqual(TEXT("Closed without a target"), Shutters.GetOpenAlpha(), 0.f);

	TestTrue(TEXT("Moves at the first sight of a target"),
	         Shutters.Advance(true, IdleStep, MoveSeconds, StayOpenSeconds));
	TestTrue(TEXT("The first step is small, whatever the idle interval was"), Shutters.GetOpenAlpha() < 0.1f);
	for (int32 Step = 0; Step < 10; ++Step)
	{
		Shutters.Advance(true, Frame, MoveSeconds, StayOpenSeconds);
	}
	TestEqual(TEXT("Open after half a second"), Shutters.GetOpenAlpha(), 1.f);
	TestTrue(TEXT("At rest when open"), Shutters.GetIsAtRest());

	Shutters.Advance(false, 3.f, MoveSeconds, StayOpenSeconds);
	TestEqual(TEXT("Waits for a new target"), Shutters.GetOpenAlpha(), 1.f);
	Shutters.Advance(true, IdleStep, MoveSeconds, StayOpenSeconds);
	Shutters.Advance(false, 3.f, MoveSeconds, StayOpenSeconds);
	TestEqual(TEXT("A new target starts the wait again"), Shutters.GetOpenAlpha(), 1.f);
	Shutters.Advance(false, 1.5f, MoveSeconds, StayOpenSeconds);
	TestTrue(TEXT("Closes after the wait"), Shutters.GetOpenAlpha() < 1.f);
	Shutters.Advance(false, 1.f, MoveSeconds, StayOpenSeconds);
	TestEqual(TEXT("Closed at the end"), Shutters.GetOpenAlpha(), 0.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
