// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 9: what happens within one moment of a match (calls, turning on, two events at once), and numbers from variables.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack9MomentPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using EOperation = EWorldBuilderOperation;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 CountId = 1;
	constexpr int32 OtherId = 2;
	constexpr int32 RestId = 3;
	constexpr int32 SwitchId = 4;
	constexpr int32 FirstFuseId = 5;
	constexpr int32 SecondFuseId = 6;
	constexpr int32 FewLooks = 6;
	constexpr float LookSeconds = 0.5f;

	/** A match with nothing but a storage. */
	class FStorageWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Stored = 0;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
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
			{RestId, TEXT("Rest"), EHolds::Number, 0}, {SwitchId, TEXT("Open"), EHolds::YesNo, 1},
			{FirstFuseId, TEXT("First fuse"), EHolds::Timer, 0}, {SecondFuseId, TEXT("Second fuse"), EHolds::Timer, 0}};
	}

	FWorldBuilderTrigger MakeAtStart(const int32 Id, const FStatements& Actions)
	{
		return MakeTrigger(Id, {MakeStatement(EKind::MatchStarts)}, Actions);
	}

	/** @return A trigger that counts how often one of these events happens. */
	FWorldBuilderTrigger MakeCounter(const int32 Id, const FStatements& Events)
	{
		FWorldBuilderTrigger Counter = MakeTrigger(Id, Events, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
		Counter.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Counter.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		return Counter;
	}

	FWorldBuilderStatement MakeSwitchLine(const EKind Kind, const EWorldBuilderSwitch Switch)
	{
		FWorldBuilderStatement Line = MakeStatement(Kind, SwitchId);
		Line.Switch = Switch;
		return Line;
	}

	/** @return The line with a number that begins with the variable Other. @param Fixed What the operation takes. */
	FWorldBuilderStatement WithOther(const FWorldBuilderStatement& Line, const EField Field, const EOperation Operation = EOperation::Plus,
	                                 const int32 Fixed = 0)
	{
		FWorldBuilderStatement Calculated = Line;
		FWorldBuilderStatement Second = MakeStatement(EKind::FixedNumber);
		Second.Value = Fixed;
		WorldBuilderNumbers::Add(Calculated, Field, {Field, EOperation::Plus, MakeStatement(EKind::NumberInVariable, OtherId)});
		WorldBuilderNumbers::Add(Calculated, Field, {Field, Operation, Second});
		return Calculated;
	}

	/** @return What is in the variable after a few looks. */
	int32 PlayFor(const TArray<FWorldBuilderTrigger>& Triggers, const int32 VariableId, const int32 Looks, const int32 Other = 0)
	{
		FStorageWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, MakeVariables(Other));
		Runner.Advance(0.f);
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		return Runner.GetVariable(VariableId);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9ArgumentTest, "RTS.WorldBuilder.Attack9.CalledTriggerSeesTheVariable",
	WorldBuilderAttack9MomentPrivate::Flags)

/**
 * "Set Other to 1; run Tell; set Other to 2." The actions run one after the other, so Tell works with 1. In the same way "run Tell; set Open
 * to no" runs a Tell with the condition "Open is yes", because it is still yes when the line that runs Tell is reached.
 */
bool FWorldBuilderAttack9ArgumentTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9MomentPrivate;
	constexpr int32 TellId = 2;
	const FWorldBuilderStatement Call = MakeStatement(EKind::RunTrigger, TellId);
	FWorldBuilderTrigger Tell = MakeTrigger(TellId, {}, {WithOther(MakeStatement(EKind::SetVariable, CountId), EField::Value)});
	const FStatements Lanes = {MakeVariableLine(EKind::SetVariable, OtherId, 1), Call, MakeVariableLine(EKind::SetVariable, OtherId, 2)};
	TestEqual(TEXT("A single call after \"Set Other to 1\" works with"), PlayFor({MakeAtStart(1, {Lanes[0], Call}), Tell}, CountId, FewLooks), 1);
	TestEqual(TEXT("With \"Set Other to 2\" below the call, the called trigger works with"),
	          PlayFor({MakeAtStart(1, Lanes), Tell}, CountId, FewLooks), 1);

	Tell.Actions = {MakeVariableLine(EKind::SetVariable, CountId, 1)};
	Tell.Conditions = {MakeSwitchLine(EKind::SwitchVariableIs, EWorldBuilderSwitch::On)};
	const FStatements Door = {Call, MakeSwitchLine(EKind::SetSwitchVariable, EWorldBuilderSwitch::Off)};
	TestEqual(TEXT("Runs of a trigger that needs Open, called just before Open becomes no"),
	          PlayFor({MakeAtStart(1, Door), Tell}, CountId, FewLooks), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9SleeperTest, "RTS.WorldBuilder.Attack9.TurnedOnInTheFirstMoment",
	WorldBuilderAttack9MomentPrivate::Flags)

/**
 * "Set Other to 3; turn on Alarm", and Alarm waits until Other becomes at least 3. The hint of "Turn a trigger on" says that what it waits for
 * can be true already and that it runs right away then. That may not depend on whether the match has just started.
 */
bool FWorldBuilderAttack9SleeperTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9MomentPrivate;
	constexpr int32 Goal = 3;
	constexpr int32 AlarmId = 2;
	const FWorldBuilderStatement TurnOn = MakeStatement(EKind::TurnTriggerOn, AlarmId);
	const auto CountAlarms = [](const FWorldBuilderStatement& Event, const FStatements& Actions)
	{
		FWorldBuilderTrigger Alarm = MakeCounter(AlarmId, {Event});
		Alarm.bIsInitiallyOn = false;
		return PlayFor({MakeAtStart(1, Actions), Alarm}, CountId, FewLooks);
	};
	const FWorldBuilderStatement Reaches = MakeVariableLine(EKind::VariableReaches, OtherId, Goal);
	const FWorldBuilderStatement SetGoal = MakeVariableLine(EKind::SetVariable, OtherId, Goal);
	TestEqual(TEXT("Alarms when a number is set and the trigger turned on one second after the start"),
	          CountAlarms(Reaches, {MakeWait(1.f), SetGoal, TurnOn}), 1);
	TestEqual(TEXT("Alarms when both happen at the start of the match"), CountAlarms(Reaches, {SetGoal, TurnOn}), 1);
	const FWorldBuilderStatement Closes = MakeSwitchLine(EKind::SwitchVariableChanges, EWorldBuilderSwitch::Off);
	const FWorldBuilderStatement Close = MakeSwitchLine(EKind::SetSwitchVariable, EWorldBuilderSwitch::Off);
	TestEqual(TEXT("Alarms when Open becomes no and the trigger is turned on at the start of the match"), CountAlarms(Closes, {Close, TurnOn}), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9FinishedTest, "RTS.WorldBuilder.Attack9.TwoTriggersInOneMoment",
	WorldBuilderAttack9MomentPrivate::Flags)

/**
 * "First task has run" and "Second task has run" are the two events of a trigger that adds 1 to Count; at 2 the mission is won. When both tasks
 * run in the same half second, both count. Otherwise the mission cannot be won any more.
 */
bool FWorldBuilderAttack9FinishedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9MomentPrivate;
	constexpr int32 Tasks = 2;
	const FStatements Task = {MakeStatement(EKind::WinMatch)};
	const FWorldBuilderTrigger Counter = MakeCounter(3, {MakeStatement(EKind::TriggerRan, 1), MakeStatement(EKind::TriggerRan, 2)});
	FWorldBuilderStatement Late = MakeStatement(EKind::TimePassed);
	Late.Minutes = 2.f / 60.f;
	TestEqual(TEXT("Tasks counted when the second runs two seconds after the first"),
	          PlayFor({MakeAtStart(1, Task), MakeTrigger(2, {Late}, Task), Counter}, CountId, 2 * FewLooks), Tasks);
	TestEqual(TEXT("Tasks counted when both run in the same moment"),
	          PlayFor({MakeAtStart(1, Task), MakeAtStart(2, Task), Counter}, CountId, 2 * FewLooks), Tasks);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9FusesTest, "RTS.WorldBuilder.Attack9.TwoTimersInOneMoment",
	WorldBuilderAttack9MomentPrivate::Flags)

/** One trigger counts the bombs of two timers. Two timers that end together are two bombs, as when they end a second apart. */
bool FWorldBuilderAttack9FusesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9MomentPrivate;
	constexpr int32 Bombs = 2;
	constexpr int32 Looks = 20;
	const FWorldBuilderTrigger Counter =
		MakeCounter(2, {MakeStatement(EKind::TimerEnds, FirstFuseId), MakeStatement(EKind::TimerEnds, SecondFuseId)});
	const auto CountBombs = [&Counter](const float FirstSeconds, const float SecondSeconds)
	{
		FWorldBuilderStatement First = MakeStatement(EKind::StartTimer, FirstFuseId);
		First.Seconds = FirstSeconds;
		FWorldBuilderStatement Second = MakeStatement(EKind::StartTimer, SecondFuseId);
		Second.Seconds = SecondSeconds;
		return PlayFor({MakeAtStart(1, {First, Second}), Counter}, CountId, Looks);
	};
	TestEqual(TEXT("Bombs counted with timers of 5 and 6 s"), CountBombs(5.f, 6.f), Bombs);
	TestEqual(TEXT("Bombs counted with two timers of 5 s"), CountBombs(5.f, 5.f), Bombs);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9PriceTest, "RTS.WorldBuilder.Attack9.StorageAgainstASmallPrice",
	WorldBuilderAttack9MomentPrivate::Flags)

/**
 * A shop: "If the storage holds [Other] or more, take [Other]", with the price in a variable. With 40 in storage the player can pay 30, and
 * "take" really takes 30, so the condition may not ask for 50.
 */
bool FWorldBuilderAttack9PriceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9MomentPrivate;
	constexpr int32 Stored = 40;
	const auto GetCanPay = [](const int32 Price)
	{
		FWorldBuilderTrigger Shop = MakeAtStart(1, {MakeStatement(EKind::WinMatch)});
		Shop.Conditions = {WithOther(MakeStatement(EKind::HasResource), EField::Amount)};
		FStorageWorld World;
		World.Stored = Stored;
		FWorldBuilderTriggerRunner Runner({Shop}, World, Seed, MakeVariables(Price));
		Runner.Advance(0.f);
		return Runner.GetRuns(0) == 1;
	};
	for (const int32 Price : {0, 30, 40, 41, 60})
	{
		const bool bCanPay = Price <= Stored;
		TestEqual(FString::Printf(TEXT("Whether a storage of %d holds a calculated %d or more"), Stored, Price), GetCanPay(Price), bCanPay);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9ChanceTest, "RTS.WorldBuilder.Attack9.CalculatedChance",
	WorldBuilderAttack9MomentPrivate::Flags)

/** "By chance, [Other] % of the time", with 0 for easy matches and 100 for hard ones: never and always, not 1 in 20 the wrong way. */
bool FWorldBuilderAttack9ChanceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9MomentPrivate;
	constexpr int32 Tries = 500;
	constexpr int32 Looks = 10;
	constexpr int32 Certain = 100;
	const FWorldBuilderStatement Chance = WithOther(MakeStatement(EKind::Chance), EField::Percent);
	FWorldBuilderStatement Repeat = MakeStatement(EKind::RepeatTimes);
	Repeat.Number = Tries;
	const FWorldBuilderTrigger Dice =
		MakeAtStart(1, MakeBlock(Repeat, MakeBranch({Chance}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)})));
	TestEqual(FString::Printf(TEXT("How often a chance of a calculated 0 %% comes true in %d tries"), Tries), PlayFor({Dice}, CountId, Looks, 0), 0);
	TestEqual(FString::Printf(TEXT("How often a chance of a calculated 100 %% comes true in %d tries"), Tries),
	          PlayFor({Dice}, CountId, Looks, Certain), Tries);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9DivisionTest, "RTS.WorldBuilder.Attack9.DivisionAndRestFit",
	WorldBuilderAttack9MomentPrivate::Flags)

/**
 * A message "[Count] min [Rest] s left": Count is Other divided by 60, and Rest is "what is left after dividing" by 60. Together they are the
 * number again; 90 seconds are not "2 min 30 s".
 */
bool FWorldBuilderAttack9DivisionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9MomentPrivate;
	constexpr int32 Minute = 60;
	const FWorldBuilderTrigger Clock =
		MakeAtStart(1, {WithOther(MakeStatement(EKind::SetVariable, CountId), EField::Value, EOperation::Divide, Minute),
			WithOther(MakeStatement(EKind::SetVariable, RestId), EField::Value, EOperation::Remainder, Minute)});
	for (const int32 Seconds : {60, 75, 90, 119})
	{
		const int32 Whole = PlayFor({Clock}, CountId, 1, Seconds);
		const int32 Rest = PlayFor({Clock}, RestId, 1, Seconds);
		TestEqual(FString::Printf(TEXT("%d s are shown as %d min %d s; together that is"), Seconds, Whole, Rest), Whole * Minute + Rest, Seconds);
	}
	return true;
}

#endif
