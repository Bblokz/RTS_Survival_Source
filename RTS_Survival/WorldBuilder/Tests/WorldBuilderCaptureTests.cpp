// Copyright (C) Bas Blokzijl - All rights reserved.

// How the match notices that something was captured, and when units from the air go on patrol, without a level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderAirPatrols.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCaptureWatch.h"

namespace WorldBuilderCaptureTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Player = 1;
	constexpr int32 Enemy = 2;
	constexpr int32 Nobody = INDEX_NONE;
	constexpr float LookSeconds = 0.5f;

	FWorldBuilderCaptureSight MakeCapture(const int32 Capturing, const float SecondsLeft)
	{
		FWorldBuilderCaptureSight Sight;
		Sight.CapturingPlayer = Capturing;
		Sight.SecondsLeft = SecondsLeft;
		return Sight;
	}

	/** A tower that stays and says who has it. */
	FWorldBuilderCaptureSight MakeHolder(const int32 Holding)
	{
		FWorldBuilderCaptureSight Sight;
		Sight.bSaysHolder = true;
		Sight.HoldingPlayer = Holding;
		return Sight;
	}

	/** @return What each look told. */
	TArray<int32> WatchAll(const TArray<FWorldBuilderCaptureSight>& Sights)
	{
		FWorldBuilderCaptureWatch Watch;
		TArray<int32> Told;
		for (const FWorldBuilderCaptureSight& Sight : Sights)
		{
			Told.Add(Watch.Look(Sight, LookSeconds));
		}
		return Told;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCaptureWatchTest, "RTS.WorldBuilder.CaptureWatch", WorldBuilderCaptureTestsPrivate::Flags)

bool FWorldBuilderCaptureWatchTest::RunTest(const FString&)
{
	using namespace WorldBuilderCaptureTestsPrivate;
	const FWorldBuilderCaptureSight Nothing;
	TestTrue(TEXT("A bunker is gone when its time is over"),
	         WatchAll({Nothing, MakeCapture(Player, 0.9f), MakeCapture(Player, 0.4f), Nothing, Nothing})
	         == TArray<int32>({Nobody, Nobody, Nobody, Player, Nobody}));
	TestTrue(TEXT("Who walks away captures nothing"),
	         WatchAll({MakeCapture(Player, 5.f), MakeCapture(Player, 4.5f), Nothing}) == TArray<int32>({Nobody, Nobody, Nobody}));
	FWorldBuilderCaptureSight BrokenOff;
	BrokenOff.bIsUntaken = true;
	TestTrue(TEXT("Nor who is destroyed in the last moment"),
	         WatchAll({MakeCapture(Player, 0.9f), MakeCapture(Player, 0.4f), BrokenOff}) == TArray<int32>({Nobody, Nobody, Nobody}));
	TestTrue(TEXT("The enemy captures too"), WatchAll({MakeCapture(Enemy, 0.2f), Nothing}) == TArray<int32>({Nobody, Enemy}));
	TestTrue(TEXT("A tower says who has it"),
	         WatchAll({MakeHolder(Nobody), MakeHolder(Player), MakeHolder(Player), MakeHolder(Enemy), MakeHolder(Nobody)})
	         == TArray<int32>({Nobody, Player, Nobody, Enemy, Nobody}));
	TestTrue(TEXT("A tower that is destroyed is not captured"), WatchAll({MakeHolder(Player), Nothing}) == TArray<int32>({Player, Nobody}));
	FWorldBuilderCaptureWatch Station;
	(void)Station.Look(MakeHolder(Player), LookSeconds);
	TestEqual(TEXT("They hold the station"), Station.GetHolder(), Player);
	(void)Station.Look(MakeHolder(Nobody), LookSeconds);
	TestEqual(TEXT("Knocked out, nobody holds it"), Station.GetHolder(), Nobody);
	(void)Station.Look(MakeHolder(Enemy), LookSeconds);
	(void)Station.Look(Nothing, LookSeconds);
	TestEqual(TEXT("Nobody holds one that is gone"), Station.GetHolder(), Nobody);
	FWorldBuilderCaptureWatch Bunker;
	(void)Bunker.Look(MakeCapture(Player, 0.2f), LookSeconds);
	(void)Bunker.Look(Nothing, LookSeconds);
	(void)Bunker.Look(Nothing, LookSeconds);
	TestEqual(TEXT("A captured bunker is gone, and theirs"), Bunker.GetHolder(), Player);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAirPatrolTest, "RTS.WorldBuilder.AirPatrol", WorldBuilderCaptureTestsPrivate::Flags)

bool FWorldBuilderAirPatrolTest::RunTest(const FString&)
{
	using namespace WorldBuilderCaptureTestsPrivate;
	constexpr bool bIsOver = true;
	constexpr bool bIsLoading = true;
	constexpr double Soon = 1.0;
	constexpr double VeryLong = 60.0;
	FWorldBuilderGroup Group;
	Group.Type = EWorldBuilderGroupType::AirDrop;
	TestFalse(TEXT("Without stops the enemy AI takes the units"), FWorldBuilderAirPatrols::GetIsWanted(Group));
	Group.Route.SetNum(1);
	TestFalse(TEXT("One stop is no patrol"), FWorldBuilderAirPatrols::GetIsWanted(Group));
	Group.Route.SetNum(WorldBuilderMissionLimits::MinPatrolPoints);
	TestTrue(TEXT("Two are"), FWorldBuilderAirPatrols::GetIsWanted(Group));
	Group.Type = EWorldBuilderGroupType::AttackWave;
	TestFalse(TEXT("A wave attacks"), FWorldBuilderAirPatrols::GetIsWanted(Group));

	TestFalse(TEXT("They wait for the other planes"), FWorldBuilderAirPatrols::GetSetsOff(2, not bIsOver, not bIsLoading, Soon));
	TestTrue(TEXT("All of them are there"), FWorldBuilderAirPatrols::GetSetsOff(0, not bIsOver, not bIsLoading, Soon));
	TestTrue(TEXT("The others were shot down"), FWorldBuilderAirPatrols::GetSetsOff(2, bIsOver, not bIsLoading, Soon));
	TestFalse(TEXT("A squad needs its soldiers first"), FWorldBuilderAirPatrols::GetSetsOff(0, bIsOver, bIsLoading, Soon));
	TestTrue(TEXT("Nobody waits for ever"), FWorldBuilderAirPatrols::GetSetsOff(2, not bIsOver, bIsLoading, VeryLong));
	return true;
}

#endif
