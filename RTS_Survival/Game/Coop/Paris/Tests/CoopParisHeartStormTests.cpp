// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CoopParisHeartStorm.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHeartStormTest, "RTS.Coop.Paris.Test.HeartStorm",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCoopParisHeartStormTest::RunTest(const FString&)
{
	using FStorm = FCoopParisHeartStorm;
	TestTrue(TEXT("ten set out at once"), FStorm::GetSetsOut({10, 0}, 0.0));
	TestFalse(TEXT("nine wait"), FStorm::GetSetsOut({9, 0}, 60.0));
	TestTrue(TEXT("four are enough after two minutes"), FStorm::GetSetsOut({4, 0}, 120.0));
	TestFalse(TEXT("three are not"), FStorm::GetSetsOut({3, 0}, 120.0));
	TestTrue(TEXT("nobody waits longer than four minutes"), FStorm::GetSetsOut({1, 0}, 240.0));
	TestFalse(TEXT("without tanks nobody sets out"), FStorm::GetSetsOut({0, 0}, 1000.0));

	TestFalse(TEXT("three of ten go on"), FStorm::GetIsOver({0, 3}, 10));
	TestTrue(TEXT("two of ten wait for others"), FStorm::GetIsOver({0, 2}, 10));
	TestFalse(TEXT("a single tank is not called back at once"), FStorm::GetIsOver({0, 1}, 1));
	TestTrue(TEXT("until it is gone"), FStorm::GetIsOver({0, 0}, 1));

	constexpr double Beside = 1000.0;
	constexpr double Deep = 11000.0;
	TestFalse(TEXT("outside the cover nobody leaves"), FStorm::GetMustLeave(0.f, Deep));
	TestFalse(TEXT("at the edge a tank stays for half its clock"), FStorm::GetMustLeave(0.5f, Beside));
	TestTrue(TEXT("deep inside it has to go by then"), FStorm::GetMustLeave(0.5f, Deep));
	TestFalse(TEXT("but not when it has just arrived"), FStorm::GetMustLeave(0.2f, Deep));

	FStorm Storm;
	TestFalse(TEXT("the first look only starts the clock"), Storm.Step({5, 0}, 1000.0));
	TestTrue(TEXT("a wave begins"), Storm.Step({10, 0}, 1005.0));
	TestTrue(TEXT("it attacks"), Storm.GetIsAttacking());
	TestFalse(TEXT("it goes on"), Storm.Step({0, 8}, 1010.0));
	TestTrue(TEXT("it ends"), Storm.Step({0, 2}, 1015.0));
	TestFalse(TEXT("the wait starts again"), Storm.Step({4, 0}, 1130.0));
	TestTrue(TEXT("the second wave"), Storm.Step({4, 0}, 1136.0));
	TestEqual(TEXT("two waves"), Storm.GetWave(), 2);
	return true;
}
#endif
