// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 19: how the time of the trigger check grows. The list of triggers shows its problems, so it runs while the player works.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack19CheckPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using FTriggers = TArray<FWorldBuilderTrigger>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1919;
	constexpr int32 RegionKey = 50000;
	constexpr int32 CountId = 1;
	// Shorter than this nobody minds, whatever the reason.
	constexpr double LeastSeconds = 0.25;
	// The larger map of each pair has four times as much. Work that grows with the square takes sixteen times as long.
	constexpr int32 Times = 4;
	constexpr double MostTimes = 8.0;

	/** @return The shortest of a few tries, because other programs disturb the clock. */
	double Measure(const TFunctionRef<void()> Work)
	{
		constexpr int32 MostTries = 3;
		constexpr double LongEnough = 1.0;
		double Shortest = TNumericLimits<double>::Max();
		double Total = 0.0;
		for (int32 Index = 0; Index < MostTries && Total < LongEnough; ++Index)
		{
			const double Before = FPlatformTime::Seconds();
			Work();
			const double Seconds = FPlatformTime::Seconds() - Before;
			Shortest = FMath::Min(Shortest, Seconds);
			Total += Seconds;
		}
		return Shortest;
	}

	double Check(const FWorldBuilderDocument& Document)
	{
		const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		return Measure([&Document, Catalog] { (void)WorldBuilderTriggerCheck::Find(Document, *Catalog); });
	}

	double Check(const FTriggers& Triggers)
	{
		FWorldBuilderDocument Document;
		Document.Header.Type = EWorldBuilderMapType::Mission;
		Document.Mission.Triggers = Triggers;
		return Check(Document);
	}

	FWorldBuilderTrigger MakeEndless(const int32 Id, const FStatements& Events, const FStatements& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, Events, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		return Trigger;
	}

	FWorldBuilderStatement MakeRun(const int32 Id)
	{
		return MakeStatement(EKind::RunTrigger, Id);
	}

	/** @return Triggers that can run again; each runs the next one. */
	FTriggers MakeChain(const int32 Count)
	{
		FTriggers Triggers;
		for (int32 Id = 1; Id <= Count; ++Id)
		{
			Triggers.Add(MakeEndless(Id, {MakeStatement(EKind::MatchStarts)}, {Id < Count ? MakeRun(Id + 1) : MakeMessage(TEXT("End"))}));
		}
		return Triggers;
	}

	/** @return Steps of a mission. Each runs the next step, and also a helper that does so a second later. */
	FTriggers MakeLadder(const int32 Steps)
	{
		FTriggers Triggers;
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const int32 Id = Step * 2 + 1;
			const int32 Helper = Id + 1;
			const int32 Next = Id + 2;
			const bool bIsLast = Step + 1 == Steps;
			const FWorldBuilderStatement Go = bIsLast ? MakeMessage(TEXT("End")) : MakeRun(Next);
			Triggers.Add(MakeEndless(Id, {MakeStatement(EKind::MatchStarts)}, {MakeRun(Helper), Go}));
			Triggers.Add(MakeEndless(Helper, {MakeStatement(EKind::MatchStarts)}, {MakeWait(1.f), Go}));
		}
		return Triggers;
	}

	/** @return The numbers from 1, in an order that is always the same. */
	TArray<int32> Shuffle(const int32 Count)
	{
		FRandomStream Random(Seed);
		TArray<int32> Ids;
		for (int32 Id = 1; Id <= Count; ++Id)
		{
			Ids.Add(Id);
		}
		for (int32 Index = Count - 1; Index > 0; --Index)
		{
			Ids.Swap(Index, Random.RandRange(0, Index));
		}
		return Ids;
	}

	/**
	 * @return A story in which each trigger waits for the one before it, while the list has them in any order.
	 * @param Lines So many actions stand in each below a wait until the one before has run.
	 */
	FTriggers MakeStory(const int32 Count, const int32 Lines)
	{
		const TArray<int32> Order = Shuffle(Count);
		FTriggers Triggers;
		Triggers.SetNum(Count);
		for (int32 Chapter = 0; Chapter < Count; ++Chapter)
		{
			const int32 Id = Order[Chapter];
			const int32 Before = Chapter == 0 ? INDEX_NONE : Order[Chapter - 1];
			const FWorldBuilderStatement Begin = Chapter == 0 ? MakeStatement(EKind::MatchStarts) : MakeStatement(EKind::TriggerRan, Before);
			FStatements Actions = {MakeMessage(TEXT("Chapter"))};
			if (Lines > 0 && Chapter > 0)
			{
				FWorldBuilderStatement Wait = WorldBuilderStatements::Make(EKind::WaitUntil);
				Wait.Seconds = 0.f;
				Actions = MakeBlock(Wait, {}, {MakeStatement(EKind::TriggerHasRun, Before)});
				Actions.AddDefaulted(Lines);
				for (int32 Line = Actions.Num() - Lines; Line < Actions.Num(); ++Line)
				{
					Actions[Line] = MakeVariableLine(EKind::ChangeVariable, CountId, 1);
				}
			}
			Triggers[Id - 1] = MakeTrigger(Id, {Begin}, Actions);
		}
		return Triggers;
	}

	/** @return Triggers that send wave after wave: run the first trigger, wait, run it again, and so on. */
	FTriggers MakeWaves(const int32 Count, const int32 WavesEach)
	{
		constexpr float RestSeconds = 20.f;
		constexpr int32 WaveId = 1;
		FTriggers Triggers = {MakeEndless(WaveId, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(TEXT("Wave"))})};
		FStatements Actions;
		for (int32 Wave = 0; Wave < WavesEach; ++Wave)
		{
			Actions.Append({MakeRun(WaveId), MakeWait(RestSeconds)});
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Triggers.Add(MakeTrigger(WaveId + 1 + Index, {MakeStatement(EKind::MatchStarts)}, Actions));
		}
		return Triggers;
	}

	/** @return A mission with a region in one corner, one start and many trees elsewhere. */
	TSharedRef<FWorldBuilderDocument> MakeForest(const int32 Trees)
	{
		constexpr int32 PerRow = 100;
		constexpr double GapCm = 200.0;
		constexpr double CornerCm = -20000.0;
		constexpr double RadiusCm = 1000.0;
		const TSharedRef<FWorldBuilderDocument> Document = MakeShared<FWorldBuilderDocument>();
		Document->Header.Type = EWorldBuilderMapType::Mission;
		Document->Header.Starts.SetNum(1);
		FWorldBuilderPoint& Region = Document->Mission.Points.AddDefaulted_GetRef();
		Region.Key = RegionKey;
		Region.Name = TEXT("Corner");
		Region.Position = FVector2D(CornerCm, CornerCm);
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(RadiusCm, RadiusCm);
		for (int32 Index = 0; Index < Trees; ++Index)
		{
			FWorldBuilderObject Tree;
			Tree.CatalogId = TEXT("attack19_tree");
			Tree.Position = FVector2D(GapCm * (Index / PerRow), GapCm * (Index % PerRow));
			Document->AddObject(Tree);
		}
		return Document;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19ChainTest, "RTS.WorldBuilder.Attack19.CheckOfAChainThatCanRunAgain",
	WorldBuilderAttack19CheckPrivate::Flags)

/** A long chain of triggers without a maximum number of runs: four times as many links are about four times the work. */
bool FWorldBuilderAttack19ChainTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19CheckPrivate;
	constexpr int32 Many = WorldBuilderTriggerLimits::MaxTriggers;
	const double Few = Check(MakeChain(Many / Times));
	const double All = Check(MakeChain(Many));
	TestTrue(FString::Printf(TEXT("The check takes %.3f s for a chain of %d triggers and %.3f s for one of %d"), Few, Many / Times, All, Many),
	         All < LeastSeconds || All < Few * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19LadderTest, "RTS.WorldBuilder.Attack19.CheckOfStepsWithTwoWaysToTheNext",
	WorldBuilderAttack19CheckPrivate::Flags)

/** Between two steps of a mission are two ways, one of them with a wait. A part of a full map must not hold the player up. */
bool FWorldBuilderAttack19LadderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19CheckPrivate;
	constexpr int32 Many = 160;
	const FTriggers Large = MakeLadder(Many);
	const double Few = Check(MakeLadder(Many / Times));
	const double All = Check(Large);
	TestTrue(FString::Printf(TEXT("The check takes %.3f s for %d steps and %.3f s for %d, which are %d triggers"), Few, Many / Times, All, Many,
	                         Large.Num()), All < LeastSeconds || All < Few * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19StoryTest, "RTS.WorldBuilder.Attack19.PossibleInAStoryInAnyOrder",
	WorldBuilderAttack19CheckPrivate::Flags)

/** Each trigger waits for the one before it in the story, but the player has sorted the list in another way. */
bool FWorldBuilderAttack19StoryTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19CheckPrivate;
	constexpr int32 Many = WorldBuilderTriggerLimits::MaxTriggers;
	constexpr int32 NoLines = 0;
	const auto Look = [this](const int32 Count)
	{
		FWorldBuilderMission Mission;
		Mission.Triggers = MakeStory(Count, NoLines);
		TArray<bool> Possible;
		const double Seconds = Measure([&Mission, &Possible] { Possible = WorldBuilderTriggers::ListPossible(Mission); });
		TestFalse(FString::Printf(TEXT("Some of the %d triggers are said to be impossible"), Count),
		          MakeArrayView(Possible).Left(Count).Contains(false));
		return Seconds;
	};
	const double Few = Look(Many / Times);
	const double All = Look(Many);
	TestTrue(FString::Printf(TEXT("Finding what is possible takes %.3f s for %d triggers and %.3f s for %d (order of seed %d)"),
	                         Few, Many / Times, All, Many, Seed), All < LeastSeconds || All < Few * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19BelowTest, "RTS.WorldBuilder.Attack19.PossibleWithManyActionsBelowWaits",
	WorldBuilderAttack19CheckPrivate::Flags)

/** The same story, and each trigger waits until the one before it has run and then has a long list of actions. */
bool FWorldBuilderAttack19BelowTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19CheckPrivate;
	constexpr int32 Many = 300;
	constexpr int32 Lines = 50;
	const auto Look = [](const int32 Count)
	{
		FWorldBuilderMission Mission;
		Mission.Variables = {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, 0}};
		Mission.Triggers = MakeStory(Count, Lines);
		return Measure([&Mission] { (void)WorldBuilderTriggers::ListPossible(Mission); });
	};
	const double Few = Look(Many / Times);
	const double All = Look(Many);
	TestTrue(FString::Printf(TEXT("Finding what is possible takes %.3f s for %d triggers and %.3f s for %d, with %d actions each (seed %d)"),
	                         Few, Many / Times, All, Many, Lines, Seed), All < LeastSeconds || All < Few * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19WavesTest, "RTS.WorldBuilder.Attack19.CheckOfWaveAfterWave",
	WorldBuilderAttack19CheckPrivate::Flags)

/** "Send wave, wait 20 s, send wave, ...": as many lines in few long lists or in many short ones are about the same work. */
bool FWorldBuilderAttack19WavesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19CheckPrivate;
	constexpr int32 LongLists = 200;
	constexpr int32 MostWaves = WorldBuilderTriggerLimits::MaxActions / 2;
	constexpr int32 Shorter = 5;
	const double Short = Check(MakeWaves(LongLists * Shorter, MostWaves / Shorter));
	const double Long = Check(MakeWaves(LongLists, MostWaves));
	TestTrue(FString::Printf(TEXT("The check of %d waves takes %.3f s in %d triggers and %.3f s in %d"), LongLists * MostWaves, Short,
	                         LongLists * Shorter, Long, LongLists), Long < LeastSeconds || Long < Short * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19RegionTest, "RTS.WorldBuilder.Attack19.CheckOfRegionsOnAMapWithAForest",
	WorldBuilderAttack19CheckPrivate::Flags)

/** Triggers that wait until a player enters a region are the most usual ones. A forest elsewhere on the map must not slow their check. */
bool FWorldBuilderAttack19RegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19CheckPrivate;
	constexpr int32 Trees = 16000;
	constexpr int32 Count = 1000;
	FTriggers Triggers;
	for (int32 Id = 1; Id <= Count; ++Id)
	{
		FWorldBuilderStatement Enter = MakeStatement(EKind::UnitsEnter, RegionKey);
		Enter.Side = EWorldBuilderTriggerSide::FirstPlayer;
		Triggers.Add(MakeTrigger(Id, {Enter}, {MakeMessage(TEXT("Seen"))}));
	}
	const TSharedRef<FWorldBuilderDocument> Empty = MakeForest(0);
	const TSharedRef<FWorldBuilderDocument> Forest = MakeForest(Trees);
	const double OnlyForest = Check(*Forest);
	Empty->Mission.Triggers = Triggers;
	Forest->Mission.Triggers = Triggers;
	const double OnlyTriggers = Check(*Empty);
	const double Both = Check(*Forest);
	TestTrue(FString::Printf(TEXT("The check of %d triggers takes %.3f s on an empty map and %.3f s with %d trees outside the region"), Count,
	                         OnlyTriggers, Both, Trees), Both < LeastSeconds || Both < (OnlyForest + OnlyTriggers) * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19FieldTest, "RTS.WorldBuilder.Attack19.CheckOfConditionsOnResources",
	WorldBuilderAttack19CheckPrivate::Flags)

/** The player has deleted the resource field that many conditions ask about. The check has to say so, and soon. */
bool FWorldBuilderAttack19FieldTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19CheckPrivate;
	constexpr int32 Trees = 16000;
	constexpr int32 Count = 400;
	constexpr int32 ConditionsEach = 6;
	FStatements Conditions;
	Conditions.Init(MakeStatement(EKind::ResourcesAreUsedUp, RegionKey), ConditionsEach);
	FTriggers Triggers;
	for (int32 Id = 1; Id <= Count; ++Id)
	{
		Triggers.Add_GetRef(MakeTrigger(Id, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(TEXT("Empty"))})).Conditions = Conditions;
	}
	const TSharedRef<FWorldBuilderDocument> Empty = MakeForest(0);
	const TSharedRef<FWorldBuilderDocument> Forest = MakeForest(Trees);
	const double OnlyForest = Check(*Forest);
	Empty->Mission.Triggers = Triggers;
	Forest->Mission.Triggers = Triggers;
	const double OnlyTriggers = Check(*Empty);
	const double Both = Check(*Forest);
	TestTrue(FString::Printf(TEXT("The check of %d conditions takes %.3f s on an empty map and %.3f s with %d trees outside the region"),
	                         Count * ConditionsEach, OnlyTriggers, Both, Trees),
	         Both < LeastSeconds || Both < (OnlyForest + OnlyTriggers) * MostTimes);
	return true;
}

#endif
