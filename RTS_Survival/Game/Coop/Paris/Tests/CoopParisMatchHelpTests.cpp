// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CoopParisMatchHelp.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisMatchHelpTest, "RTS.Coop.Paris.Test.MatchHelp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCoopParisMatchHelpTest::RunTest(const FString&)
{
	const FCoopParisMatchHelp Steps({1500.0, 2000.0, 2500.0, 3000.0}, 4200.0);
	TestEqual(TEXT("no help at first"), Steps.GetHoldCeiling(1500.0), 1.f);
	TestEqual(TEXT("the first nest"), Steps.GetHoldCeiling(1501.0), 0.75f);
	TestEqual(TEXT("the second nest"), Steps.GetHoldCeiling(2001.0), 0.5f);
	TestEqual(TEXT("the third nest"), Steps.GetHoldCeiling(2999.0), 0.25f);
	TestEqual(TEXT("empty"), Steps.GetHoldCeiling(3001.0), 0.f);
	TestFalse(TEXT("the mother nest is fought without help"), Steps.GetHelpsAgainstHeart(4200.0));
	TestTrue(TEXT("until its time"), Steps.GetHelpsAgainstHeart(4201.0));

	const FCoopParisMatchHelp Once({3600.0}, 4200.0);
	TestEqual(TEXT("a single time changes nothing before it"), Once.GetHoldCeiling(3599.0), 1.f);
	TestEqual(TEXT("and then empties the hold"), Once.GetHoldCeiling(3601.0), 0.f);
	return true;
}
#endif
