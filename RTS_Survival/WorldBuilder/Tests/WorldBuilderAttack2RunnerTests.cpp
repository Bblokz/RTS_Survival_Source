// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 2: single promises of the trigger runner: timers, pauses, calculated numbers, crowds of events and endless loops.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack2RunnerPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;

	constexpr int32 Seed = 1945;
	constexpr int32 CountId = 1;
	constexpr int32 FuseId = 2;
	constexpr int32 RegionKey = 11;
	constexpr int32 FirstBunker = 21;
	constexpr int32 SecondBunker = 22;
	constexpr float LookSeconds = 0.5f;
	constexpr float MinuteSeconds = 60.f;

	/** A match in which the test decides what is lost and whether units come. */
	class FPlainWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Lost = 0;
		TSet<int32> Destroyed;
		// How many of the actions that create units bring some; none do after that.
		int32 Arriving = MAX_int32;
		FStatements Done;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(const int32 Key) const override { return Destroyed.Contains(Key) ? 0 : 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::NewToRTS; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}

		virtual TArray<int32> ListHappened(const FWorldBuilderStatement&, bool) override
		{
			TArray<int32> Numbers;
			Numbers.Init(INDEX_NONE, Lost);
			return Numbers;
		}

		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement);
			const bool bBrings = WorldBuilderStatements::GetBringsUnits(Statement.Kind) && Arriving > 0;
			Arriving -= bBrings ? 1 : 0;
			return bBrings ? --LastNumber : INDEX_NONE;
		}

		int32 CountDone(const EKind Kind) const
		{
			return Done.FilterByPredicate([Kind](const FWorldBuilderStatement& Each) { return Each.Kind == Kind; }).Num();
		}

	private:
		int32 LastNumber = -100;
	};

	TArray<FWorldBuilderVariable> MakeVariables(const int32 Count = 0)
	{
		return {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, Count}, {FuseId, TEXT("Fuse"), EWorldBuilderVariableType::Timer, 0}};
	}

	FWorldBuilderTrigger MakeRepeating(const int32 Id, const FStatements& Events, const FStatements& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, Events, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		return Trigger;
	}

	FWorldBuilderStatement MakeTime(const EKind Kind, const float Minutes)
	{
		FWorldBuilderStatement Event = MakeStatement(Kind);
		Event.Minutes = Minutes;
		return Event;
	}

	/** Lets the variable decide a number of a line, and adds something to it. */
	FWorldBuilderStatement WithCount(const FWorldBuilderStatement& Line, const EField Field, const int32 Added = 0)
	{
		FWorldBuilderStatement Calculated = Line;
		FWorldBuilderStatement More = MakeStatement(EKind::FixedNumber);
		More.Value = Added;
		WorldBuilderNumbers::Add(Calculated, Field, {Field, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberInVariable, CountId)});
		WorldBuilderNumbers::Add(Calculated, Field, {Field, EWorldBuilderOperation::Plus, More});
		return Calculated;
	}

	/** @return How often a trigger counts the end of a timer that repeats. @param Looks How long each look takes. */
	int32 CountTimerEnds(const float TimerSeconds, const float PauseSeconds, const TArray<float>& Looks)
	{
		FWorldBuilderStatement Start = MakeStatement(EKind::StartTimer, FuseId);
		Start.Seconds = TimerSeconds;
		Start.TimerRepeat = EWorldBuilderTimerRepeat::Again;
		FWorldBuilderTrigger Counter =
			MakeRepeating(2, {MakeStatement(EKind::TimerEnds, FuseId)}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
		Counter.PauseSeconds = PauseSeconds;
		FPlainWorld World;
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {Start}), Counter}, World, Seed, MakeVariables());
		Runner.Advance(0.f);
		for (const float Look : Looks)
		{
			Runner.Advance(Look);
		}
		return Runner.GetVariable(CountId);
	}

	TArray<float> MakeLooks(const int32 Count, const float Seconds)
	{
		TArray<float> Looks;
		Looks.Init(Seconds, Count);
		return Looks;
	}

	/** Runs these actions once at the start of a match. */
	void RunOnce(FPlainWorld& World, const FStatements& Actions, const int32 Count)
	{
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed, MakeVariables(Count));
		Runner.Advance(LookSeconds);
		Runner.Advance(LookSeconds);
	}
}

/** @brief When the game stands still for a moment, a timer that repeats has still ended as often as its time says. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2HitchTest, "RTS.WorldBuilder.Attack2.HitchLosesNoTimerEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2HitchTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	constexpr float TimerSeconds = 2.f;
	constexpr float Pause = WorldBuilderTriggerLimits::MinPauseSeconds;
	constexpr int32 Ends = 5;
	TestEqual(TEXT("In ten looks of one second a timer of 2 s ends five times"), CountTimerEnds(TimerSeconds, Pause, MakeLooks(10, 1.f)), Ends);
	// The clock of the engine makes up for the looks that it missed, without any time in between.
	TArray<float> Hitch = {10.f};
	Hitch.Append(MakeLooks(19, 0.f));
	Hitch.Append(MakeLooks(1, 1.f));
	TestEqual(TEXT("In the same ten seconds with one hitch a timer of 2 s that repeats also ends five times"),
	          CountTimerEnds(TimerSeconds, Pause, Hitch), Ends);
	return true;
}

/** @brief A timer of 10 s sets off a trigger with the usual pause of 10 s each time, although looks are never exactly on time. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2TimerPauseTest, "RTS.WorldBuilder.Attack2.TimerAsLongAsThePause",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2TimerPauseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	constexpr int32 Wanted = 10;
	constexpr float TenSeconds = 10.f;
	const float UsualPause = FWorldBuilderTrigger().PauseSeconds;
	// Together a little more than 100 seconds; no look falls on a whole ten seconds.
	const TArray<float> Looks = MakeLooks(334, 0.3f);
	FWorldBuilderTrigger Clock =
		MakeRepeating(1, {MakeTime(EKind::EveryMinutes, TenSeconds / MinuteSeconds)}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
	Clock.PauseSeconds = TenSeconds;
	FPlainWorld World;
	FWorldBuilderTriggerRunner Runner({Clock}, World, Seed, MakeVariables());
	for (const float Look : Looks)
	{
		Runner.Advance(Look);
	}
	TestEqual(TEXT("\"Again and again\" every 10 s, with a pause of 10 s, runs ten times in 100 s"), Runner.GetVariable(CountId), Wanted);
	TestEqual(TEXT("With a pause of 1 s a repeating timer of 10 s does so too"),
	          CountTimerEnds(TenSeconds, WorldBuilderTriggerLimits::MinPauseSeconds, Looks), Wanted);
	TestEqual(FString::Printf(TEXT("And with a pause of %.0f s, which every new trigger has: no end of the timer may be lost"), UsualPause),
	          CountTimerEnds(TenSeconds, FMath::Min(UsualPause, TenSeconds), Looks), Wanted);
	return true;
}

/** @brief What comes by the clock does not wait for the pause; another event at the same moment may not take that away. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2ClockTest, "RTS.WorldBuilder.Attack2.SecondEventDoesNotStopTheClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2ClockTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	constexpr int32 Minutes = 4;
	const FWorldBuilderStatement Clock = MakeTime(EKind::EveryMinutes, 1.f);
	const FWorldBuilderStatement Passed = MakeTime(EKind::TimePassed, 2.f);
	const auto CountRuns = [](const FStatements& Events)
	{
		FWorldBuilderTrigger Trigger = MakeRepeating(1, Events, {MakeStatement(EKind::WinMatch)});
		Trigger.PauseSeconds = MinuteSeconds + MinuteSeconds / 2.f;
		FPlainWorld World;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
		for (int32 Minute = 0; Minute < Minutes; ++Minute)
		{
			Runner.Advance(MinuteSeconds);
		}
		return Runner.GetRuns(0);
	};
	TestEqual(TEXT("Every minute, although the pause is longer"), CountRuns({Clock}), Minutes);
	TestEqual(TEXT("With another event behind it as well"), CountRuns({Clock, Passed}), Minutes);
	TestEqual(TEXT("And with the other event in front of it: one more event may not lead to fewer runs"), CountRuns({Passed, Clock}), Minutes);
	return true;
}

/** @brief "Give 100 x destroyed tanks" gives nothing when none is destroyed, and "0 units on easy" brings none. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2NothingTest, "RTS.WorldBuilder.Attack2.CalculatedZeroGivesNothing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2NothingTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, RegionKey);
	Create.UnitId = TEXT("test_unit");
	const FWorldBuilderStatement Gift = WithCount(MakeStatement(EKind::GiveResource), EField::Amount);
	const FStatements Actions = {Gift, WithCount(Create, EField::Number)};
	const auto Count = [&Actions](const int32 Value)
	{
		FPlainWorld World;
		RunOnce(World, Actions, Value);
		FIntPoint Given = FIntPoint::ZeroValue;
		for (const FWorldBuilderStatement& Each : World.Done)
		{
			Given.X += Each.Kind == EKind::GiveResource ? Each.Amount : 0;
			Given.Y += Each.Kind == EKind::CreateUnits ? Each.Number : 0;
		}
		return Given;
	};
	TestEqual(TEXT("With 100 it gives 100"), Count(100).X, 100);
	TestEqual(TEXT("With 3 it brings 3 units"), Count(3).Y, 3);
	for (const int32 Value : {0, -5})
	{
		const FIntPoint Given = Count(Value);
		TestEqual(FString::Printf(TEXT("Resources given when the calculated amount is %d"), Value), Given.X, 0);
		TestEqual(FString::Printf(TEXT("Units created when the calculated number is %d"), Value), Given.Y, 0);
	}
	return true;
}

/** @brief "Wait until ..., at most X seconds" does not wait for ever when X turns out to be nothing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2LongestTest, "RTS.WorldBuilder.Attack2.LongestWaitOfZeroEnds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2LongestTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	constexpr int32 Looks = 60;
	constexpr int32 Never = 999;
	const auto GetEnds = [](const int32 Longest)
	{
		const FWorldBuilderStatement Until = WithCount(MakeStatement(EKind::WaitUntil), EField::Seconds);
		FStatements Actions = MakeBlock(Until, {}, {MakeVariableLine(EKind::VariableIs, CountId, Never)});
		Actions.Add(MakeStatement(EKind::WinMatch));
		FPlainWorld World;
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed, MakeVariables(Longest));
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		return World.CountDone(EKind::WinMatch) == 1;
	};
	TestTrue(TEXT("At most 5 s: it goes on within 30 s"), GetEnds(5));
	TestTrue(TEXT("At most 1 s: it goes on within 30 s"), GetEnds(1));
	TestTrue(TEXT("At most a calculated 0 s: it goes on too, and does not wait for ever"), GetEnds(0));
	TestTrue(TEXT("At most a calculated -5 s: it goes on too, and does not wait for ever"), GetEnds(-5));
	return true;
}

/** @brief When the second round of a loop brings no units, its order may not go to the units of the first round. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2StaleTest, "RTS.WorldBuilder.Attack2.OrderIsForUnitsOfThisRound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2StaleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	constexpr int32 MakerId = 4;
	constexpr int32 Rounds = 2;
	FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, RegionKey);
	Create.UnitId = TEXT("test_unit");
	Create.EventId = MakerId;
	FWorldBuilderStatement Repeat = MakeStatement(EKind::RepeatTimes);
	Repeat.Number = Rounds;
	const FStatements Actions = MakeBlock(Repeat, {Create, MakeStatement(EKind::OrderStop, WorldBuilderFields::GetKeyOfMade(MakerId))});
	for (const int32 Arriving : {Rounds, 1, 0})
	{
		FPlainWorld World;
		World.Arriving = Arriving;
		RunOnce(World, Actions, 0);
		TestEqual(TEXT("Units are asked for in each round"), World.CountDone(EKind::CreateUnits), Rounds);
		TestEqual(FString::Printf(TEXT("Units come in %d of %d rounds, so there are as many orders to \"the created units\""), Arriving, Rounds),
		          World.CountDone(EKind::OrderStop), Arriving);
	}
	return true;
}

/** @brief "Happens once for every unit that is lost": also when a bomb kills a whole army at once. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2ManyLostTest, "RTS.WorldBuilder.Attack2.EveryLostUnitCounts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2ManyLostTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	const FWorldBuilderTrigger Counter =
		MakeRepeating(1, {MakeStatement(EKind::AnyLost)}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
	for (const int32 Lost : {80, 500})
	{
		FPlainWorld World;
		FWorldBuilderTriggerRunner Runner({Counter}, World, Seed, MakeVariables());
		World.Lost = Lost;
		Runner.Advance(LookSeconds);
		World.Lost = 0;
		Runner.Advance(LookSeconds);
		TestEqual(FString::Printf(TEXT("A trigger without any wait counts all of the %d units that are lost in one moment"), Lost),
		          Runner.GetVariable(CountId), Lost);
	}
	return true;
}

/** @brief "Happens each time that the other trigger has started its actions": also when that is several times in one moment. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2FollowTest, "RTS.WorldBuilder.Attack2.TriggerRanCountsEachRun",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2FollowTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	const FWorldBuilderTrigger First = MakeRepeating(1, {MakeStatement(EKind::AnyLost)}, {MakeStatement(EKind::WinMatch)});
	FWorldBuilderTrigger Second = MakeRepeating(2, {MakeStatement(EKind::TriggerRan, 1)}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
	Second.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
	for (const int32 Lost : {1, 3})
	{
		FPlainWorld World;
		FWorldBuilderTriggerRunner Runner({First, Second}, World, Seed, MakeVariables());
		World.Lost = Lost;
		Runner.Advance(LookSeconds);
		World.Lost = 0;
		for (int32 Look = 0; Look < 20; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		TestEqual(FString::Printf(TEXT("The first trigger runs for each of %d lost units"), Lost), Runner.GetRuns(0), Lost);
		TestEqual(FString::Printf(TEXT("The trigger that follows it counts each of its %d runs"), Lost), Runner.GetVariable(CountId), Lost);
	}
	return true;
}

/** @brief "Set Count to Count + 1" counts as well as "Add 1 to Count" when two bunkers fall at the same moment. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2SetCountTest, "RTS.WorldBuilder.Attack2.BothWaysToCountAreTheSame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2SetCountTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	const auto Count = [](const FWorldBuilderStatement& Action)
	{
		const FWorldBuilderTrigger Trigger =
			MakeRepeating(1, {MakeStatement(EKind::TargetDestroyed, FirstBunker), MakeStatement(EKind::TargetDestroyed, SecondBunker)}, {Action});
		FPlainWorld World;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, MakeVariables());
		Runner.Advance(LookSeconds);
		World.Destroyed = {FirstBunker, SecondBunker};
		Runner.Advance(LookSeconds);
		Runner.Advance(MinuteSeconds);
		return Runner.GetVariable(CountId);
	};
	constexpr int32 Bunkers = 2;
	TestEqual(TEXT("\"Add 1 to Count\" counts both bunkers"), Count(MakeVariableLine(EKind::ChangeVariable, CountId, 1)), Bunkers);
	TestEqual(TEXT("\"Set Count to Count + 1\" counts both bunkers too"),
	          Count(WithCount(MakeStatement(EKind::SetVariable, CountId), EField::Value, 1)), Bunkers);
	return true;
}

/** @brief Endless loops of some triggers may slow the others down, but not hold them back for the whole match. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2StarveTest, "RTS.WorldBuilder.Attack2.EndlessLoopsLeaveRoomForOthers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2StarveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	constexpr int32 Looks = 60;
	const auto GetEnds = [](const int32 EndlessCount)
	{
		TArray<FWorldBuilderTrigger> Triggers;
		const FStatements Endless = MakeBlock(MakeStatement(EKind::RepeatForever), {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
		for (int32 Id = 1; Id <= EndlessCount; ++Id)
		{
			Triggers.Add(MakeTrigger(Id, {MakeStatement(EKind::MatchStarts)}, Endless));
		}
		FWorldBuilderStatement Repeat = MakeStatement(EKind::RepeatTimes);
		Repeat.Number = 3;
		FStatements Honest = MakeBlock(Repeat, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
		Honest.Add(MakeStatement(EKind::WinMatch));
		Triggers.Add(MakeTrigger(EndlessCount + 1, {MakeStatement(EKind::MatchStarts)}, Honest));
		FPlainWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, MakeVariables());
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		return World.CountDone(EKind::WinMatch) == 1;
	};
	for (const int32 EndlessCount : {0, 5, 25})
	{
		TestTrue(FString::Printf(TEXT("\"Repeat 3 times\" is through after 30 s, next to %d triggers that repeat without end"), EndlessCount),
		         GetEnds(EndlessCount));
	}
	return true;
}

/** @brief A run that turns its own trigger off and on forgets the runs that were still to come, and nothing else goes wrong. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2OwnSwitchTest, "RTS.WorldBuilder.Attack2.OwnSwitchForgetsOwedRuns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2OwnSwitchTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2RunnerPrivate;
	constexpr int32 Lost = 5;
	FPlainWorld World;
	FWorldBuilderTriggerRunner Runner({MakeRepeating(1, {MakeStatement(EKind::AnyLost)},
	                                                 {MakeStatement(EKind::TurnTriggerOff, 1), MakeStatement(EKind::TurnTriggerOn, 1)})},
	                                  World, Seed);
	World.Lost = Lost;
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("Only the first of them runs"), Runner.GetRuns(0), 1);
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("The next look has its own"), Runner.GetRuns(0), 2);
	return true;
}

#endif
