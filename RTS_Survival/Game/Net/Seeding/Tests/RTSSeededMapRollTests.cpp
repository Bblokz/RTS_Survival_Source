// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSSeededMapRoll: the same pick for the same seed and place, known values that must never change (a
// host and a client of different builds would disagree), and a fair spread over the options.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Seeding/RTSSeededMapRoll.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSSeededMapRollSameInputsTest, "RTS.Net.Seeding.MapRoll.SameInputsSamePick",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSSeededMapRollSameInputsTest::RunTest(const FString& Parameters)
{
	const FVector Place(-21595.2, -15029.4, 149.0);
	// Sub-centimetre differences (a float that went through another code path) must not change the pick.
	const FVector PlaceNearlyEqual(-21595.24, -15029.38, 149.01);
	for (int32 Options = 1; Options <= 12; ++Options)
	{
		const int32 First = FRTSSeededMapRoll::RollOption(1234, Place, Options);
		TestEqual(TEXT("Same inputs, same pick"), FRTSSeededMapRoll::RollOption(1234, Place, Options), First);
		TestEqual(TEXT("Same place to the cm, same pick"),
		          FRTSSeededMapRoll::RollOption(1234, PlaceNearlyEqual, Options), First);
		TestTrue(TEXT("Pick is in range"), First >= 0 && First < Options);
	}
	TestEqual(TEXT("No options, no pick"), FRTSSeededMapRoll::RollOption(1234, Place, 0), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSSeededMapRollKnownValuesTest, "RTS.Net.Seeding.MapRoll.KnownValues",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSSeededMapRollKnownValuesTest::RunTest(const FString& Parameters)
{
	// Computed by an independent Python model of the mixing (scratchpad seedroll.py). A change here means a host
	// and a client of different builds no longer agree on the map.
	TestEqual(TEXT("Seed 0 at origin"), FRTSSeededMapRoll::MakeSeedOfPlace(0, FVector::ZeroVector), 937260802u);
	TestEqual(TEXT("Seed 1234"), FRTSSeededMapRoll::MakeSeedOfPlace(1234, FVector(-21595.0, -15029.0, 149.0)), 30807615u);
	// Half centimetres round up (floor of x + 0.5): -0.5 gives 0, 0.5 gives 1, -1.5 gives -1.
	TestEqual(TEXT("Half centimetres"), FRTSSeededMapRoll::MakeSeedOfPlace(5, FVector(0.5, -0.5, -1.5)), 231646529u);
	TestEqual(TEXT("Negative seed"), FRTSSeededMapRoll::MakeSeedOfPlace(-7, FVector(100.0, 200.0, -300.0)), 2681346489u);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSSeededMapRollSpreadTest, "RTS.Net.Seeding.MapRoll.SpreadOverOptions",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSSeededMapRollSpreadTest::RunTest(const FString& Parameters)
{
	// Actors on a regular grid (as placed by hand or by a generator) must not all pick the same option.
	constexpr int32 Options = 5;
	constexpr int32 GridSide = 40;
	int32 Counts[Options] = {};
	for (int32 X = 0; X < GridSide; ++X)
	{
		for (int32 Y = 0; Y < GridSide; ++Y)
		{
			++Counts[FRTSSeededMapRoll::RollOption(77, FVector(X * 100.0, Y * 100.0, 0.0), Options)];
		}
	}
	const int32 Expected = GridSide * GridSide / Options;
	for (const int32 Count : Counts)
	{
		TestTrue(TEXT("Each option gets between 70 and 130 percent of an even share"),
		         Count > Expected * 7 / 10 && Count < Expected * 13 / 10);
	}
	// Another match seed gives another map.
	int32 Different = 0;
	for (int32 X = 0; X < GridSide; ++X)
	{
		const FVector Place(X * 100.0, 0.0, 0.0);
		Different += FRTSSeededMapRoll::RollOption(77, Place, Options) != FRTSSeededMapRoll::RollOption(78, Place, Options);
	}
	TestTrue(TEXT("Another seed changes most picks"), Different > GridSide / 2);
	return true;
}

#endif
