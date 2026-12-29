// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CoopParisNestStorm.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisNestStormTest, "RTS.Coop.Paris.Test.NestStorm",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCoopParisNestStormTest::RunTest(const FString&)
{
	using EStage = ECoopParisStormStage;
	const auto Next = [](const EStage Stage, const FCoopParisStormCount& Count, const double Seconds = 10.0)
	{
		return FCoopParisNestStorm::GetNext(Stage, Count, Seconds);
	};
	constexpr double TooLong = 1000.0;
	FCoopParisStormCount Count;
	Count.FitAnywhere = 3;
	TestEqual(TEXT("three tanks wait"), Next(EStage::Muster, Count, TooLong), EStage::Muster);
	Count.FitAnywhere = 4;
	TestEqual(TEXT("four set out"), Next(EStage::Muster, Count), EStage::March);
	Count = {};
	Count.FitAtNest = 4;
	TestEqual(TEXT("four that already stand there begin at once"), Next(EStage::Muster, Count), EStage::Fight);

	Count = {};
	Count.Alive = 5;
	Count.Assembled = 3;
	TestEqual(TEXT("three wait for the fourth"), Next(EStage::March, Count), EStage::March);
	TestEqual(TEXT("not for ever"), Next(EStage::March, Count, TooLong), EStage::Muster);
	Count.Assembled = 4;
	TestEqual(TEXT("four attack, late or not"), Next(EStage::March, Count, TooLong), EStage::Fight);
	Count.Alive = 3;
	Count.Assembled = 3;
	TestEqual(TEXT("a group shot down on the way turns back"), Next(EStage::March, Count), EStage::Muster);

	Count = {};
	Count.Alive = 4;
	Count.Fighting = 2;
	TestEqual(TEXT("two still shoot"), Next(EStage::Fight, Count, TooLong), EStage::Fight);
	Count.Fighting = 1;
	TestEqual(TEXT("one alone goes home"), Next(EStage::Fight, Count), EStage::Muster);
	Count.Fit = 4;
	TestEqual(TEXT("four whole tanks that left the cover come back together"), Next(EStage::Fight, Count), EStage::March);
	return true;
}
#endif
