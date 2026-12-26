// Copyright (C) Bas Blokzijl - All rights reserved.

// What conditions and numbers ask the match, and variables that hold something else than a number, in a match without a level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAskTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using ECompare = EWorldBuilderCompare;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr float Look = 0.5f;
	// Variables.
	constexpr int32 Result = 1;
	constexpr int32 Clock = 2;
	constexpr int32 Alarm = 3;
	constexpr int32 Hero = 4;
	constexpr int32 Word = 5;
	constexpr int32 Spot = 6;
	// Triggers.
	constexpr int32 Asking = 1;
	constexpr int32 Once = 2;
	constexpr int32 Never = 3;
	// Something of the map.
	constexpr int32 Region = 7;
	constexpr int32 Bunker = 12;
	const FName Tank = TEXT("test_tank");

	/** A match in which the test decides what there is; it remembers every action. */
	class FAskWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		static constexpr int32 InRegion = 4;
		static constexpr int32 OnMap = 9;
		static constexpr int32 OfSide = 11;
		static constexpr int32 OfKind = 3;
		static constexpr int32 FirstUnits = -50;

		int32 Arrivals = 1;
		int32 Living = 1;
		TArray<FWorldBuilderStatement> Done;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return Arrivals; }
		virtual int32 CountLiving(int32) const override { return Living; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 CountMatching(const int32 PointKey, const FWorldBuilderPlace&) const override
		{
			return PointKey == Region ? InRegion : PointKey == INDEX_NONE ? OnMap : 0;
		}
		virtual int32 CountUnitsOf(const EWorldBuilderTriggerSide Side) const override
		{
			return Side == EWorldBuilderTriggerSide::Enemy ? OfSide : 0;
		}
		virtual int32 CountUnitsOfKind(const EWorldBuilderTriggerSide Side, const FName UnitId) const override
		{
			return Side == EWorldBuilderTriggerSide::Enemy && UnitId == Tank ? OfKind : 0;
		}
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement);
			const bool bBrings = Statement.Kind == EKind::CreateUnits || Statement.Kind == EKind::SetUnitVariable;
			return bBrings ? FirstUnits - Done.Num() : INDEX_NONE;
		}
		int32 Count(const EKind Kind) const
		{
			return Done.FilterByPredicate([Kind](const FWorldBuilderStatement& Each) { return Each.Kind == Kind; }).Num();
		}
	};

	TArray<FWorldBuilderVariable> MakeVariables()
	{
		using EType = EWorldBuilderVariableType;
		return {{Result, TEXT("Result"), EType::Number}, {Clock, TEXT("Clock"), EType::Timer}, {Alarm, TEXT("Alarm"), EType::YesNo},
			{Hero, TEXT("Hero"), EType::Unit}, {Word, TEXT("Word"), EType::Text}, {Spot, TEXT("Spot"), EType::Point}};
	}

	/** @return The triggers of a match in which one asks, one has run and one never runs. */
	TArray<FWorldBuilderTrigger> MakeTriggers(const FStatements& Actions)
	{
		const FStatements Begins = {MakeStatement(EKind::MatchStarts)};
		return {MakeTrigger(Once, Begins, {MakeVariableLine(EKind::SetVariable, Result, 0)}),
			MakeTrigger(Never, {MakeStatement(EKind::TimerEnds, Result)}, {MakeStatement(EKind::WinMatch)}), MakeTrigger(Asking, Begins, Actions)};
	}

	/** @return Whether the condition is true after some actions. */
	bool Ask(FAskWorld& World, const FWorldBuilderStatement& Condition, const FStatements& Before = {}, const int32 MatchSeed = Seed)
	{
		constexpr int32 Looks = 60;
		FStatements Actions = Before;
		Actions.Append(MakeBranch({Condition}, {MakeStatement(EKind::WinMatch)}, {MakeStatement(EKind::LoseMatch)}));
		FWorldBuilderTriggerRunner Runner(MakeTriggers(Actions), World, MatchSeed, MakeVariables());
		for (int32 Index = 0; Index < Looks && World.Count(EKind::WinMatch) + World.Count(EKind::LoseMatch) == 0; ++Index)
		{
			Runner.Advance(Look);
		}
		return World.Count(EKind::WinMatch) > 0;
	}

	bool Ask(const FWorldBuilderStatement& Condition, const FStatements& Before = {})
	{
		FAskWorld World;
		return Ask(World, Condition, Before);
	}

	/** @return The number that a source has after some actions. */
	int32 GetNumber(const FWorldBuilderStatement& Source, const FStatements& Before = {})
	{
		constexpr int32 Looks = 60;
		FWorldBuilderStatement Set = MakeVariableLine(EKind::SetVariable, Result, 0);
		WorldBuilderNumbers::Add(Set, EField::Value, {EField::Value, EWorldBuilderOperation::Plus, Source});
		FStatements Actions = Before;
		Actions.Add(Set);
		Actions.Add(MakeStatement(EKind::WinMatch));
		FAskWorld World;
		FWorldBuilderTriggerRunner Runner(MakeTriggers(Actions), World, Seed, MakeVariables());
		for (int32 Index = 0; Index < Looks && World.Count(EKind::WinMatch) == 0; ++Index)
		{
			Runner.Advance(Look);
		}
		return World.Count(EKind::WinMatch) > 0 ? Runner.GetVariable(Result) : INDEX_NONE;
	}

	FWorldBuilderStatement MakeSwitch(const EKind Kind, const bool bIsOn)
	{
		FWorldBuilderStatement Line = MakeStatement(Kind, Alarm);
		Line.Switch = bIsOn ? EWorldBuilderSwitch::On : EWorldBuilderSwitch::Off;
		return Line;
	}

	FWorldBuilderStatement MakeStart(const float Seconds)
	{
		FWorldBuilderStatement Start = MakeStatement(EKind::StartTimer, Clock);
		Start.Seconds = Seconds;
		return Start;
	}

	FWorldBuilderStatement MakePause()
	{
		FWorldBuilderStatement Pause = MakeStatement(EKind::ControlTimer, Clock);
		Pause.TimerOrder = EWorldBuilderTimerOrder::Pause;
		return Pause;
	}

	FWorldBuilderStatement MakeRemember(const int32 Units)
	{
		FWorldBuilderStatement Remember = WorldBuilderStatements::Make(EKind::SetUnitVariable);
		Remember.VariableId = Hero;
		Remember.TargetKey = Units;
		return Remember;
	}

	FWorldBuilderStatement MakeStop(const int32 Units)
	{
		FWorldBuilderStatement Stop = WorldBuilderStatements::Make(EKind::OrderStop);
		Stop.TargetKey = Units;
		return Stop;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAskUnitsTest, "RTS.WorldBuilder.Asks.Units", WorldBuilderAskTestsPrivate::Flags)

bool FWorldBuilderAskUnitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAskTestsPrivate;
	const FWorldBuilderStatement IsGone = MakeStatement(EKind::TargetIsDestroyed, Bunker);
	FAskWorld Stands;
	TestFalse(TEXT("It stands"), Ask(Stands, IsGone));
	FAskWorld Gone;
	Gone.Living = 0;
	TestTrue(TEXT("It is gone"), Ask(Gone, IsGone));
	FAskWorld Coming;
	Coming.Living = 0;
	Coming.Arrivals = 0;
	TestFalse(TEXT("What has not come yet is not gone"), Ask(Coming, IsGone));

	FWorldBuilderStatement Matching = WorldBuilderStatements::Make(EKind::MatchingUnitsInRegion);
	Matching.PointKey = Region;
	const auto AskMatching = [&Matching](const ECompare Compare, const int32 Number)
	{
		Matching.Compare = Compare;
		Matching.Number = Number;
		return Ask(Matching);
	};
	TestTrue(TEXT("At least as many as there are"), AskMatching(ECompare::AtLeast, FAskWorld::InRegion));
	TestFalse(TEXT("Not more"), AskMatching(ECompare::AtLeast, FAskWorld::InRegion + 1));
	TestTrue(TEXT("At most as many as there are"), AskMatching(ECompare::AtMost, FAskWorld::InRegion));
	TestFalse(TEXT("Not fewer"), AskMatching(ECompare::AtMost, FAskWorld::InRegion - 1));
	TestTrue(TEXT("Exactly as many"), AskMatching(ECompare::Exactly, FAskWorld::InRegion));
	Matching.PointKey = Region + 1;
	TestTrue(TEXT("In that region only"), AskMatching(ECompare::Exactly, 0));

	FWorldBuilderStatement OfSide = WorldBuilderStatements::Make(EKind::NumberOfUnits);
	OfSide.Side = EWorldBuilderTriggerSide::Enemy;
	TestEqual(TEXT("Units of a side"), GetNumber(OfSide), FAskWorld::OfSide);
	OfSide.Side = EWorldBuilderTriggerSide::Players;
	TestEqual(TEXT("Not of the other side"), GetNumber(OfSide), 0);
	FWorldBuilderStatement OfKind = WorldBuilderStatements::Make(EKind::NumberOfUnitType);
	OfKind.Side = EWorldBuilderTriggerSide::Enemy;
	OfKind.UnitId = Tank;
	TestEqual(TEXT("Units of one type"), GetNumber(OfKind), FAskWorld::OfKind);
	FWorldBuilderStatement OnMap = WorldBuilderStatements::Make(EKind::NumberOfMatching);
	TestEqual(TEXT("Units that match on the whole map"), GetNumber(OnMap), FAskWorld::OnMap);
	OnMap.Place.RegionKey = Region;
	TestEqual(TEXT("Units that match in a region"), GetNumber(OnMap), FAskWorld::InRegion);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAskTimeTest, "RTS.WorldBuilder.Asks.TimeAndRuns", WorldBuilderAskTestsPrivate::Flags)

bool FWorldBuilderAskTimeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAskTestsPrivate;
	using EState = EWorldBuilderTimerState;
	constexpr float Length = 10.f;
	const auto AskState = [](const EState State, const FStatements& Before)
	{
		FWorldBuilderStatement Is = MakeStatement(EKind::TimerIs, Clock);
		Is.TimerState = State;
		return Ask(Is, Before);
	};
	const FWorldBuilderStatement Start = MakeStart(Length);
	TestTrue(TEXT("A timer that nobody has started stands still"), AskState(EState::Stopped, {}));
	TestTrue(TEXT("A started one runs"), AskState(EState::Running, {Start}));
	TestFalse(TEXT("A started one is not stopped"), AskState(EState::Stopped, {Start}));
	TestTrue(TEXT("A paused one is paused"), AskState(EState::Paused, {Start, MakePause()}));
	TestFalse(TEXT("A paused one does not run"), AskState(EState::Running, {Start, MakePause()}));
	TestTrue(TEXT("At zero it is stopped"), AskState(EState::Stopped, {Start, MakeWait(Length + 2.f)}));

	const auto AskLeft = [](const ECompare Compare, const float Seconds, const FStatements& Before)
	{
		FWorldBuilderStatement Left = MakeStatement(EKind::TimerHasLeft, Clock);
		Left.Compare = Compare;
		Left.Seconds = Seconds;
		return Ask(Left, Before);
	};
	const FStatements Later = {Start, MakeWait(4.f)};
	TestTrue(TEXT("Some time is left"), AskLeft(ECompare::AtLeast, 5.f, Later));
	TestFalse(TEXT("But not all of it"), AskLeft(ECompare::AtLeast, 8.f, Later));
	TestTrue(TEXT("A paused one keeps its time"), AskLeft(ECompare::AtLeast, 9.f, {Start, MakePause(), MakeWait(4.f)}));

	FWorldBuilderStatement Seconds = MakeStatement(EKind::NumberOfTimer, Clock);
	const int32 Left = GetNumber(Seconds, Later);
	Seconds.TimerPart = EWorldBuilderTimerPart::Passed;
	const int32 Passed = GetNumber(Seconds, Later);
	TestTrue(TEXT("The seconds left as a number"), Left >= 5 && Left <= 6);
	TestTrue(TEXT("The seconds passed as a number"), Passed >= 4 && Passed <= 5);
	TestEqual(TEXT("A stopped timer has no seconds"), GetNumber(Seconds), 0);
	const int32 OfMatch = GetNumber(MakeStatement(EKind::NumberOfSeconds), {MakeWait(5.f)});
	TestTrue(TEXT("The seconds of the match"), OfMatch >= 5 && OfMatch <= 6);

	const FStatements Wait = {MakeWait(1.f)};
	TestTrue(TEXT("The other trigger has run"), Ask(MakeStatement(EKind::TriggerHasRun, Once), Wait));
	TestFalse(TEXT("This one never does"), Ask(MakeStatement(EKind::TriggerHasRun, Never), Wait));
	TestEqual(TEXT("How often it has run"), GetNumber(MakeStatement(EKind::NumberOfRuns, Once), Wait), 1);
	TestEqual(TEXT("Not once"), GetNumber(MakeStatement(EKind::NumberOfRuns, Never), Wait), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAskChanceTest, "RTS.WorldBuilder.Asks.ChanceAndNumbers", WorldBuilderAskTestsPrivate::Flags)

bool FWorldBuilderAskChanceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAskTestsPrivate;
	const auto CountLucky = [](const int32 Percent)
	{
		constexpr int32 Matches = 400;
		FWorldBuilderStatement Chance = MakeStatement(EKind::Chance);
		Chance.Percent = Percent;
		int32 Lucky = 0;
		for (int32 Match = 0; Match < Matches; ++Match)
		{
			FAskWorld World;
			Lucky += Ask(World, Chance, {}, Match * Seed) ? 1 : 0;
		}
		return Lucky * 100 / Matches;
	};
	const int32 Quarter = CountLucky(25);
	const int32 Most = CountLucky(75);
	TestTrue(FString::Printf(TEXT("One of four: %d%%"), Quarter), Quarter >= 17 && Quarter <= 33);
	TestTrue(FString::Printf(TEXT("Three of four: %d%%"), Most), Most >= 67 && Most <= 83);

	const auto Compare = [](const int32 First, const ECompare How, const int32 Second)
	{
		FWorldBuilderStatement Both = MakeStatement(EKind::NumbersCompare);
		Both.Value = First;
		Both.Compare = How;
		Both.SecondValue = Second;
		return Ask(Both);
	};
	TestTrue(TEXT("5 is at least 5"), Compare(5, ECompare::AtLeast, 5));
	TestFalse(TEXT("4 is not at least 5"), Compare(4, ECompare::AtLeast, 5));
	TestTrue(TEXT("-4 is at most 5"), Compare(-4, ECompare::AtMost, 5));
	TestFalse(TEXT("4 is not exactly 5"), Compare(4, ECompare::Exactly, 5));

	FWorldBuilderStatement Calculated = MakeStatement(EKind::NumbersCompare);
	Calculated.Compare = ECompare::Exactly;
	FWorldBuilderStatement Units = WorldBuilderStatements::Make(EKind::NumberOfUnits);
	Units.Side = EWorldBuilderTriggerSide::Enemy;
	WorldBuilderNumbers::Add(Calculated, EField::Value, {EField::Value, EWorldBuilderOperation::Plus, Units});
	WorldBuilderNumbers::Add(Calculated, EField::SecondValue, {EField::SecondValue, EWorldBuilderOperation::Plus, Units});
	TestTrue(TEXT("Both sides can be calculated"), Ask(Calculated));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAskSwitchTest, "RTS.WorldBuilder.Asks.YesNo", WorldBuilderAskTestsPrivate::Flags)

bool FWorldBuilderAskSwitchTest::RunTest(const FString&)
{
	using namespace WorldBuilderAskTestsPrivate;
	constexpr bool bIsOn = true;
	const FWorldBuilderStatement IsOn = MakeSwitch(EKind::SwitchVariableIs, bIsOn);
	const FWorldBuilderStatement IsOff = MakeSwitch(EKind::SwitchVariableIs, not bIsOn);
	const FWorldBuilderStatement TurnOn = MakeSwitch(EKind::SetSwitchVariable, bIsOn);
	const FWorldBuilderStatement TurnOff = MakeSwitch(EKind::SetSwitchVariable, not bIsOn);
	TestTrue(TEXT("It starts with no"), Ask(IsOff) && not Ask(IsOn));
	TestTrue(TEXT("It becomes yes"), Ask(IsOn, {TurnOn}) && not Ask(IsOff, {TurnOn}));
	TestTrue(TEXT("It becomes no again"), Ask(IsOff, {TurnOn, TurnOff}));

	const auto CountChanges = [](const FStatements& Actions, const bool bToYes, const int32 StartValue)
	{
		constexpr int32 Looks = 80;
		FWorldBuilderTrigger Listens = MakeTrigger(Once, {MakeSwitch(EKind::SwitchVariableChanges, bToYes)}, {MakeStatement(EKind::WinMatch)});
		Listens.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Listens.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		TArray<FWorldBuilderVariable> Variables = MakeVariables();
		Variables[Alarm - 1].Start = StartValue;
		FAskWorld World;
		FWorldBuilderTriggerRunner Runner({MakeTrigger(Asking, {MakeStatement(EKind::MatchStarts)}, Actions), Listens}, World, Seed, Variables);
		for (int32 Index = 0; Index < Looks; ++Index)
		{
			Runner.Advance(Look);
		}
		return World.Count(EKind::WinMatch);
	};
	const FWorldBuilderStatement Wait = MakeWait(6.f);
	const FStatements Often = {Wait, TurnOn, Wait, TurnOn, Wait, TurnOff, Wait, TurnOn};
	TestEqual(TEXT("Each time that it becomes yes, but not when it was yes already"), CountChanges(Often, bIsOn, 0), 2);
	TestEqual(TEXT("When it becomes no"), CountChanges(Often, not bIsOn, 0), 1);
	TestEqual(TEXT("What it starts with is no change"), CountChanges({Wait}, bIsOn, 1), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAskRememberedTest, "RTS.WorldBuilder.Asks.Remembered", WorldBuilderAskTestsPrivate::Flags)

bool FWorldBuilderAskRememberedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAskTestsPrivate;
	const auto AskFilled = [](const int32 Variable, const FStatements& Before) { return Ask(MakeStatement(EKind::VariableIsKnown, Variable), Before); };
	const FWorldBuilderStatement Remember = MakeRemember(Bunker);
	const FWorldBuilderStatement Forget = MakeStatement(EKind::ForgetVariable, Hero);
	for (const int32 Variable : {Hero, Word, Spot})
	{
		TestFalse(TEXT("It starts empty"), AskFilled(Variable, {}));
	}
	TestTrue(TEXT("A remembered unit fills it"), AskFilled(Hero, {Remember}));
	TestFalse(TEXT("It can be emptied"), AskFilled(Hero, {Remember, Forget}));
	FWorldBuilderStatement Say = MakeStatement(EKind::SetTextVariable, Word);
	Say.Text = TEXT("Falke");
	TestTrue(TEXT("A text fills it"), AskFilled(Word, {Say}));

	const FWorldBuilderStatement Stop = MakeStop(WorldBuilderFields::GetKeyOfVariable(Hero));
	const auto Play = [](FAskWorld& World, const FStatements& Actions)
	{
		constexpr int32 Looks = 4;
		constexpr int32 Place = 2;
		FWorldBuilderTriggerRunner Runner(MakeTriggers(Actions), World, Seed, MakeVariables());
		for (int32 Index = 0; Index < Looks; ++Index)
		{
			Runner.Advance(Look);
		}
		return Runner.GetSkipped(Place);
	};
	const auto FindStopped = [](const FAskWorld& World)
	{
		const FWorldBuilderStatement* const Order = World.Done.FindByPredicate([](const FWorldBuilderStatement& Each)
		{
			return Each.Kind == EKind::OrderStop;
		});
		return Order ? Order->TargetKey : INDEX_NONE;
	};
	FAskWorld OfMap;
	TestEqual(TEXT("Nothing is skipped"), Play(OfMap, {Remember, Stop}), 0);
	TestEqual(TEXT("The order goes to the unit of the map"), FindStopped(OfMap), Bunker);
	FAskWorld Empty;
	TestEqual(TEXT("An empty variable skips the order"), Play(Empty, {Remember, Forget, Stop}), 1);
	TestEqual(TEXT("So nobody gets it"), FindStopped(Empty), static_cast<int32>(INDEX_NONE));

	FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, Region);
	Create.UnitId = Tank;
	FAskWorld Made;
	TestEqual(TEXT("Units just created can be remembered"), Play(Made, {Create, MakeRemember(WorldBuilderFields::JustCreated), Stop}), 0);
	TestTrue(TEXT("Then the order goes to them"), FindStopped(Made) < INDEX_NONE);
	return true;
}

#endif
