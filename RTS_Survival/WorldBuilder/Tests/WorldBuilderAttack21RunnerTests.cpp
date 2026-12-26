// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 21: the repairs of the trigger runner. Two events of one moment in the other order, calculated numbers above the slider instead
// of below it, and a timer that a called trigger starts instead of the trigger that waits.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack21RunnerPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 CountId = 1;
	constexpr int32 OtherId = 2;
	constexpr int32 FuseId = 3;
	constexpr double LookSeconds = 0.5;
	// Of a PC with 30 frames per second.
	constexpr double SlowestFrame = 1.0 / 30.0;

	/** A match with a storage and a crowd. */
	class FCrowdWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Stored = 0;
		int32 Soldiers = 0;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return Soldiers; }
		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return Stored; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement&) override { return INDEX_NONE; }
		virtual void Report(const FString&) override {}
	};

	TArray<FWorldBuilderVariable> MakeVariables(const int32 Other = 0)
	{
		using EHolds = EWorldBuilderVariableType;
		return {{CountId, TEXT("Count"), EHolds::Number, 0}, {OtherId, TEXT("Other"), EHolds::Number, Other},
			{FuseId, TEXT("Fuse"), EHolds::Timer, 0}};
	}

	FWorldBuilderTrigger MakeEndless(const int32 Id, const FStatements& Events, const FStatements& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, Events, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		return Trigger;
	}

	FWorldBuilderStatement MakeStart(const float Seconds)
	{
		FWorldBuilderStatement Start = MakeStatement(EKind::StartTimer, FuseId);
		Start.Seconds = Seconds;
		Start.TimerRepeat = EWorldBuilderTimerRepeat::Once;
		return Start;
	}

	/** @return The line with the variable Other as its number. */
	FWorldBuilderStatement WithOther(const FWorldBuilderStatement& Line, const EField Field)
	{
		FWorldBuilderStatement Calculated = Line;
		WorldBuilderNumbers::Add(Calculated, Field, {Field, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberInVariable, OtherId)});
		return Calculated;
	}

	/** Lets the match go on, with looks that come at most this much after their half second, as those of a real match do. */
	void PlayFor(FWorldBuilderTriggerRunner& Runner, const double TotalSeconds, const double LongestFrame)
	{
		FRandomStream Random(Seed);
		double Before = 0.0;
		Runner.Advance(0.f);
		for (int32 Look = 1; Look * LookSeconds <= TotalSeconds; ++Look)
		{
			const double Now = Look * LookSeconds + LongestFrame * Random.FRand();
			Runner.Advance(static_cast<float>(Now - Before));
			Before = Now;
		}
	}

	/** @return What a trigger with these two events has counted after a bit more than a minute. */
	int32 CountMoments(const FStatements& AtStart, const FWorldBuilderTrigger& Setter, const FStatements& Events)
	{
		constexpr double TotalSeconds = 65.0;
		constexpr double OnTime = 0.0;
		FCrowdWorld World;
		const FWorldBuilderTrigger Counter = MakeEndless(3, Events, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, AtStart), Setter, Counter}, World, Seed,
		                                  MakeVariables());
		PlayFor(Runner, TotalSeconds, OnTime);
		return Runner.GetVariable(CountId);
	}
}

/**
 * One trigger counts "1 minute has passed" and "Other becomes at least 1", and both happen in the same moment. "In one run together they would
 * count as one", so two events are two runs. That only works with the time above the variable: when the player drags the two event lines into
 * the other order, the same match counts 1. The same with "every minute" and a timer.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21EventOrderTest, "RTS.WorldBuilder.Attack21.CountDoesNotAskForTheOrderOfEvents",
	WorldBuilderAttack21RunnerPrivate::Flags)

bool FWorldBuilderAttack21EventOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21RunnerPrivate;
	constexpr float MinuteSeconds = 60.f;
	const FStatements Nothing = {MakeStatement(EKind::WinMatch)};
	FWorldBuilderStatement Passed = MakeStatement(EKind::TimePassed);
	Passed.Minutes = 1.f;
	FWorldBuilderStatement Every = MakeStatement(EKind::EveryMinutes);
	Every.Minutes = 1.f;
	const FWorldBuilderStatement Reaches = MakeVariableLine(EKind::VariableReaches, OtherId, 1);
	const FWorldBuilderStatement Ends = MakeStatement(EKind::TimerEnds, FuseId);
	const FWorldBuilderTrigger Setter = MakeTrigger(2, {Passed}, {MakeVariableLine(EKind::SetVariable, OtherId, 1)});

	const int32 TimeFirst = CountMoments(Nothing, Setter, {Passed, Reaches});
	const int32 VariableFirst = CountMoments(Nothing, Setter, {Reaches, Passed});
	TestEqual(FString::Printf(TEXT("Count with the variable above the time; with the time above the variable it is %d"), TimeFirst),
	          VariableFirst, TimeFirst);

	const FStatements LightFuse = {MakeStart(MinuteSeconds)};
	const int32 EveryFirst = CountMoments(LightFuse, Setter, {Every, Ends});
	const int32 TimerFirst = CountMoments(LightFuse, Setter, {Ends, Every});
	TestEqual(FString::Printf(TEXT("Count with the timer above \"every minute\"; the other way round it is %d"), EveryFirst), TimerFirst,
	          EveryFirst);
	return true;
}

/**
 * "Units of the enemy in the yard: at least [Other]", with the number in a variable that grows with each wave. "Conditions compare with the
 * exact number." The least of the slider no longer counts for that, but its most still does: with 120 soldiers there the condition is true for
 * 150 as well, because it asks for 100.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21CrowdTest, "RTS.WorldBuilder.Attack21.UnitsAgainstALargeNumber",
	WorldBuilderAttack21RunnerPrivate::Flags)

bool FWorldBuilderAttack21CrowdTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21RunnerPrivate;
	constexpr int32 AnyRegion = 1;
	constexpr int32 Soldiers = 120;
	for (const int32 Wanted : {90, 120, 121, 150})
	{
		FWorldBuilderTrigger Alarm = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::WinMatch)});
		FWorldBuilderStatement InRegion = MakeStatement(EKind::UnitsInRegion, AnyRegion);
		InRegion.Compare = EWorldBuilderCompare::AtLeast;
		Alarm.Conditions = {WithOther(InRegion, EField::Number)};
		FCrowdWorld World;
		World.Soldiers = Soldiers;
		FWorldBuilderTriggerRunner Runner({Alarm}, World, Seed, MakeVariables(Wanted));
		Runner.Advance(0.f);
		TestEqual(FString::Printf(TEXT("Whether %d soldiers in a region are at least a calculated %d"), Soldiers, Wanted), Runner.GetRuns(0) == 1,
		          Soldiers >= Wanted);
	}
	return true;
}

/**
 * The shop of round 9 with a large price: "If the storage holds [Other] or more". A base with a refinery stores more than the 2000 of the slider.
 * With 2100 in it a price of 2500 counts as paid, both for the condition and for the event "Resource reached".
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21PriceTest, "RTS.WorldBuilder.Attack21.StorageAgainstALargePrice",
	WorldBuilderAttack21RunnerPrivate::Flags)

bool FWorldBuilderAttack21PriceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21RunnerPrivate;
	constexpr int32 Stored = 2100;
	const auto GetRuns = [](const FWorldBuilderTrigger& Trigger, const int32 Price)
	{
		FCrowdWorld World;
		World.Stored = Stored;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, MakeVariables(Price));
		Runner.Advance(0.f);
		return Runner.GetRuns(0);
	};
	const FStatements Win = {MakeStatement(EKind::WinMatch)};
	FWorldBuilderTrigger Shop = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Win);
	Shop.Conditions = {WithOther(MakeStatement(EKind::HasResource), EField::Amount)};
	const FWorldBuilderTrigger Full = MakeTrigger(1, {WithOther(MakeStatement(EKind::ResourceReached), EField::Amount)}, Win);
	for (const int32 Price : {1900, 2100, 2101, 2500})
	{
		const int32 Expected = Price <= Stored ? 1 : 0;
		TestEqual(FString::Printf(TEXT("Condition: a storage of %d holds a calculated %d or more"), Stored, Price), GetRuns(Shop, Price), Expected);
		TestEqual(FString::Printf(TEXT("Event: a storage of %d reaches a calculated %d"), Stored, Price), GetRuns(Full, Price), Expected);
	}
	return true;
}

/**
 * "Wait 1 s, run Arm the bomb, wait 5 s, if Fuse is stopped the bomb goes off", and Arm the bomb starts Fuse with 5 s. "Run a trigger" runs the
 * other one at once, before the next action, so the timer and the wait begin together and the bomb goes off every time, as it does when the
 * timer is started in the trigger itself. The called trigger counts from the look instead of from the end of the wait.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21FuseTest, "RTS.WorldBuilder.Attack21.TimerOfACalledTriggerAndWaitAgree",
	WorldBuilderAttack21RunnerPrivate::Flags)

bool FWorldBuilderAttack21FuseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21RunnerPrivate;
	constexpr int32 Bombs = 40;
	constexpr int32 ArmId = 2;
	constexpr double TotalSeconds = 260.0;
	constexpr double OnTime = 0.0;
	constexpr float FuseSeconds = 5.f;
	FWorldBuilderStatement IsOut = MakeStatement(EKind::TimerIs, FuseId);
	IsOut.TimerState = EWorldBuilderTimerState::Stopped;
	FStatements Round = {MakeWait(1.f), MakeStatement(EKind::RunTrigger, ArmId), MakeWait(FuseSeconds)};
	Round.Append(MakeBranch({IsOut}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)}));
	FWorldBuilderStatement Repeat = MakeStatement(EKind::RepeatTimes);
	Repeat.Number = Bombs;
	const TArray<FWorldBuilderTrigger> Triggers = {
		MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, MakeBlock(Repeat, Round)), MakeEndless(ArmId, {}, {MakeStart(FuseSeconds)})
	};
	for (const double LongestFrame : {OnTime, SlowestFrame})
	{
		FCrowdWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, MakeVariables());
		PlayFor(Runner, TotalSeconds, LongestFrame);
		TestEqual(TEXT("How often the bomb is armed"), Runner.GetRuns(1), Bombs);
		TestEqual(FString::Printf(TEXT("Bombs that go off with looks up to %.3f s late (seed %d)"), LongestFrame, Seed),
		          Runner.GetVariable(CountId), Bombs);
	}
	return true;
}

#endif
