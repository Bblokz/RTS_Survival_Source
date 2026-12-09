// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Missions/DivisionEntry/MissionDivisionOutcomeRules.h"
#include "RTS_Survival/WorldCampaign/WorldDivisions/WorldDivisionMissionLosses.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMissionDivisionOutcomeFateTest, "RTS.DivisionEntry.OutcomeFate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMissionDivisionOutcomeFateTest::RunTest(const FString& Parameters)
{
	using namespace MissionDivisionOutcomeRules;
	constexpr int32 SpawnedUnits = 5;
	constexpr int32 SomeSurvivors = 2;

	TestTrue(TEXT("Not arrived yet: not entered"),
	          GetDivisionFate(false, 0, false, 0) == EWorldMissionDivisionFate::NotEntered);
	TestTrue(TEXT("Still spawning (not arrived) even with units counted: not entered"),
	          GetDivisionFate(false, SpawnedUnits, true, SpawnedUnits) == EWorldMissionDivisionFate::NotEntered);
	TestTrue(TEXT("Arrived but nothing spawned (failed): not entered"),
	          GetDivisionFate(true, 0, true, 0) == EWorldMissionDivisionFate::NotEntered);
	TestTrue(TEXT("Arrived, all alive: survived"),
	          GetDivisionFate(true, SpawnedUnits, true, SpawnedUnits) == EWorldMissionDivisionFate::Survived);
	TestTrue(TEXT("Arrived, some alive: survived"),
	          GetDivisionFate(true, SpawnedUnits, true, SomeSurvivors) == EWorldMissionDivisionFate::Survived);
	TestTrue(TEXT("Arrived, none alive: destroyed"),
	          GetDivisionFate(true, SpawnedUnits, true, 0) == EWorldMissionDivisionFate::Destroyed);
	TestTrue(TEXT("Arrived but untracked (spawner gone) and none counted: survived, never removed by mistake"),
	          GetDivisionFate(true, SpawnedUnits, false, 0) == EWorldMissionDivisionFate::Survived);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMissionDivisionLossRemovalTest, "RTS.DivisionEntry.LossRemoval",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMissionDivisionLossRemovalTest::RunTest(const FString& Parameters)
{
	using namespace WorldDivisionMissionLosses;
	const ETankSubtype TypeA = ETankSubtype::Tank_T34_76;
	const ETankSubtype TypeB = ETankSubtype::Tank_T34_85;
	const ETankSubtype TypeC = ETankSubtype::Tank_ZilAmmo;
	const ETankSubtype TypeMissing = ETankSubtype::Tank_T26;

	TArray<ETankSubtype> Roster = {TypeA, TypeB, TypeA, TypeC};
	const int32 RemovedCount = RemoveLostEntries(Roster, TArray<ETankSubtype>{TypeA, TypeMissing, TypeC});
	TestEqual(TEXT("Lost entries with a match are removed, the one without is skipped"), RemovedCount, 2);
	TestTrue(TEXT("Roster keeps the rest in order (the last A went)"),
	         Roster == TArray<ETankSubtype>{TypeA, TypeB});

	const int32 OverLossCount = RemoveLostEntries(Roster, TArray<ETankSubtype>{TypeA, TypeA, TypeB});
	TestEqual(TEXT("More losses of a type than entries remove only what is there"), OverLossCount, 2);
	TestTrue(TEXT("Roster can run empty"), Roster.IsEmpty());

	TArray<ESquadSubtype> SquadRoster = {ESquadSubtype::Squad_Rus_Mosin, ESquadSubtype::Squad_Rus_Mosin};
	TestEqual(TEXT("No losses remove nothing"), RemoveLostEntries(SquadRoster, TArray<ESquadSubtype>()), 0);
	TestEqual(TEXT("Squad roster unchanged"), SquadRoster.Num(), 2);
	return true;
}

#endif
