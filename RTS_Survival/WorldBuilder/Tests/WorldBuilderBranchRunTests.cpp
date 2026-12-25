// Copyright (C) Bas Blokzijl - All rights reserved.

// Variables, If/Then/Else and the unit that set a trigger off, in a match without a level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderBranchRunTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;

	constexpr int32 RegionKey = 11;
	constexpr int32 ForceKey = 12;
	constexpr int32 CountId = 1;
	constexpr int32 Seed = 1945;
	constexpr float MinuteSeconds = 60.f;

	/** A match that numbers the causes, and in which the test decides what is there. */
	class FCauseWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Units = 0;
		int32 Arrivals = 1;
		int32 Living = 1;
		// Causes of which nothing is left.
		TSet<int32> Dead;
		TArray<EKind> Done;
		TArray<int32> Targets;
		TArray<int32> Places;
		TArray<int32> Forgotten;
		TArray<FString> Reports;
		// The last number that was given out.
		int32 LastCause = -100;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return Units; }
		virtual int32 CountArrivals(const int32 Key) const override { return Key < INDEX_NONE ? 1 : Arrivals; }
		virtual int32 CountLiving(const int32 Key) const override { return Key < INDEX_NONE ? (Dead.Contains(Key) ? 0 : 1) : Living; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString& Text) override { Reports.Add(Text); }
		virtual void ForgetCause(const int32 Cause) override { Forgotten.Add(Cause); }

		virtual int32 NoteCause(const FWorldBuilderStatement& Event, const int32 Known) override
		{
			const bool bIsThere = Event.Kind == EKind::TargetDestroyed ? Living > 0 : Units > 0;
			if (Known != INDEX_NONE || not bIsThere)
			{
				return Known;
			}
			return --LastCause;
		}

		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement.Kind);
			Targets.Add(Statement.TargetKey);
			Places.Add(Statement.PointKey);
			return INDEX_NONE;
		}
	};

	FWorldBuilderStatement MakeTime(const EKind Kind, const float Minutes)
	{
		FWorldBuilderStatement Event = MakeStatement(Kind);
		Event.Minutes = Minutes;
		return Event;
	}

	/** @return What a trigger with these actions does until long after its last wait. */
	TArray<EKind> Play(const FStatements& Actions, const int32 Start)
	{
		constexpr int32 Steps = 10;
		constexpr float Step = 3.f;
		FCauseWorld World;
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed,
		                                  {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, Start}});
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			Runner.Advance(Step);
		}
		return World.Done;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderVariableRunTest, "RTS.WorldBuilder.VariableRuns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderVariableRunTest::RunTest(const FString&)
{
	using namespace WorldBuilderBranchRunTestsPrivate;
	const FWorldBuilderStatement AddOne = MakeVariableLine(EKind::ChangeVariable, CountId, 1);
	const FWorldBuilderStatement Win = MakeStatement(EKind::WinMatch);
	FWorldBuilderTrigger Counter = MakeTrigger(1, {MakeTime(EKind::EveryMinutes, 1.f)}, {AddOne});
	Counter.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	const FWorldBuilderStatement Three = MakeVariableLine(EKind::VariableReaches, CountId, 3);
	const FWorldBuilderStatement ExactlyTwo = MakeVariableLine(EKind::VariableReaches, CountId, 2, EWorldBuilderCompare::Exactly);
	const FWorldBuilderStatement AtMostFive = MakeVariableLine(EKind::VariableReaches, CountId, 5, EWorldBuilderCompare::AtMost);
	FWorldBuilderTrigger Each = MakeTrigger(3, {ExactlyTwo}, {Win});
	Each.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	FCauseWorld World;
	FWorldBuilderTriggerRunner Runner({Counter, MakeTrigger(2, {Three}, {Win}), Each, MakeTrigger(4, {AtMostFive}, {Win})}, World, Seed,
	                                  {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, 0}});
	TArray<int32> Values;
	TArray<int32> Reached;
	for (int32 Minute = 0; Minute < 5; ++Minute)
	{
		Runner.Advance(MinuteSeconds);
		Values.Add(Runner.GetVariable(CountId));
		Reached.Add(Runner.GetRuns(1));
	}
	TestTrue(TEXT("It counts"), Values == TArray<int32>{1, 2, 3, 4, 5});
	TestTrue(TEXT("The third time sets the other one off, once"), Reached == TArray<int32>{0, 0, 1, 1, 1});
	TestEqual(TEXT("Exactly happens only then"), Runner.GetRuns(2), 1);
	TestEqual(TEXT("What is true from the start does not happen"), Runner.GetRuns(3), 0);
	TestEqual(TEXT("An unknown variable"), Runner.GetVariable(99), 0);

	// Two bunkers that fall together are two, also when the first run is still waiting.
	FCauseWorld Bunkers;
	const FWorldBuilderStatement Fallen = MakeStatement(EKind::TargetDestroyed, ForceKey);
	FWorldBuilderTrigger Count = MakeTrigger(1, {Fallen, Fallen}, {AddOne, MakeWait(1.f)});
	Count.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	FWorldBuilderTriggerRunner Ruins({Count}, Bunkers, Seed, {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, 0}});
	Ruins.Advance(1.f);
	Bunkers.Living = 0;
	for (int32 Second = 0; Second < 4; ++Second)
	{
		Ruins.Advance(1.f);
	}
	TestTrue(TEXT("Every one that falls counts"), Ruins.GetVariable(CountId) == 2 && Ruins.GetRuns(0) == 2);

	// Up and down again within one look still counts as a change.
	const FStatements UpAndDown = {MakeVariableLine(EKind::SetVariable, CountId, 3), MakeVariableLine(EKind::ChangeVariable, CountId, -3)};
	FWorldBuilderTriggerRunner Quick({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, UpAndDown), MakeTrigger(2, {Three}, {Win})}, World,
	                                 Seed, {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, 0}});
	Quick.Advance(1.f);
	TestTrue(TEXT("A short moment is enough"), Quick.GetRuns(1) == 1 && Quick.GetVariable(CountId) == 0);

	const FWorldBuilderStatement Much = MakeVariableLine(EKind::ChangeVariable, CountId, WorldBuilderVariableLimits::MaxValue);
	FWorldBuilderTriggerRunner Rich({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {Much, Much, Much})}, World, Seed,
	                                {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, 0}});
	Rich.Advance(1.f);
	TestEqual(TEXT("There is a limit"), Rich.GetVariable(CountId), WorldBuilderVariableLimits::MaxValue);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBranchRunTest, "RTS.WorldBuilder.BranchRuns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBranchRunTest::RunTest(const FString&)
{
	using namespace WorldBuilderBranchRunTestsPrivate;
	using FKinds = TArray<EKind>;
	constexpr float WaitSeconds = 5.f;
	const FWorldBuilderStatement Two = MakeVariableLine(EKind::VariableIs, CountId, 2);
	const FWorldBuilderStatement Nine = MakeVariableLine(EKind::VariableIs, CountId, 9);
	const FWorldBuilderStatement Win = MakeStatement(EKind::WinMatch);
	const FWorldBuilderStatement Lose = MakeStatement(EKind::LoseMatch);
	const FWorldBuilderStatement Words = MakeMessage(TEXT("Test"));
	const FWorldBuilderStatement Ping = MakeStatement(EKind::PingPlace, RegionKey);
	FStatements Actions = MakeBranch({Two}, {Words, MakeWait(WaitSeconds), Ping}, {Lose});
	Actions.Add(Win);
	TestTrue(TEXT("Then, with a wait in it"), Play(Actions, 2) == FKinds{EKind::ShowMessage, EKind::PingPlace, EKind::WinMatch});
	TestTrue(TEXT("Else"), Play(Actions, 1) == FKinds{EKind::LoseMatch, EKind::WinMatch});
	FStatements Off = Actions;
	Off[0].bIsEnabled = false;
	TestTrue(TEXT("An If that is off"), Play(Off, 2) == FKinds{EKind::WinMatch});
	TestTrue(TEXT("No conditions"), Play(MakeBranch({}, {Win}, {Lose}), 0) == FKinds{EKind::WinMatch});
	FStatements Both = MakeBranch({Two, Nine}, {Win}, {Lose});
	TestTrue(TEXT("All of them"), Play(Both, 2) == FKinds{EKind::LoseMatch});
	Both[0].Needs = EWorldBuilderNeeds::AnyCondition;
	TestTrue(TEXT("One of them"), Play(Both, 2) == FKinds{EKind::WinMatch});
	FWorldBuilderStatement NotNine = Nine;
	NotNine.bIsNegated = true;
	FStatements Else = MakeBranch({NotNine}, {MakeWait(WaitSeconds), Win}, {Lose});
	Else.Add(Ping);
	TestTrue(TEXT("One in the Else of another"), Play(MakeBranch({Nine}, {Words}, Else), 2) == FKinds{EKind::WinMatch, EKind::PingPlace});

	// No list of marks may hold the match up, whatever its order.
	constexpr int32 Length = 5;
	for (const FStatements& List : ListEveryOrder(Length))
	{
		(void)Play(List, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCauseRunTest, "RTS.WorldBuilder.CauseRuns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderCauseRunTest::RunTest(const FString&)
{
	using namespace WorldBuilderBranchRunTestsPrivate;
	constexpr float WaitSeconds = 5.f;
	constexpr float LongSeconds = 20.f;
	constexpr int32 Cause = WorldBuilderFields::Cause;
	const FWorldBuilderStatement Enter = MakeStatement(EKind::UnitsEnter, RegionKey);
	const FWorldBuilderStatement Destroy = MakeStatement(EKind::DestroyTarget, Cause);
	FWorldBuilderTrigger Trap = MakeTrigger(1, {Enter}, {MakeStatement(EKind::PingPlace, Cause), MakeWait(WaitSeconds), Destroy});
	Trap.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	Trap.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
	FCauseWorld World;
	FWorldBuilderTriggerRunner Runner({Trap}, World, Seed);
	const auto Look = [&World, &Runner](const int32 Units, const float Seconds)
	{
		World.Units = Units;
		Runner.Advance(Seconds);
	};
	Look(0, 1.f);
	Look(1, 1.f);
	const int32 First = World.LastCause;
	TestTrue(TEXT("The place of the first units"), World.Places == TArray<int32>{First});
	Look(0, 1.f);
	Look(1, 1.f);
	TestTrue(TEXT("Others come while the first run waits"), World.LastCause < First && Runner.GetRuns(0) == 1);
	Look(1, LongSeconds);
	TestTrue(TEXT("It still means the first ones"), World.Targets.Last() == First && World.Done.Last() == EKind::DestroyTarget);
	Look(0, 1.f);
	Look(1, 1.f);
	Look(1, LongSeconds);
	TestTrue(TEXT("The next run has its own"), Runner.GetRuns(0) == 2 && World.Targets.Last() == World.LastCause && World.LastCause < First);
	TestTrue(TEXT("Nothing is kept for longer than it takes"), World.Forgotten.Contains(First) && World.Forgotten.Contains(World.LastCause));

	// What is destroyed was noted while it still stood.
	FCauseWorld Ruins;
	const FWorldBuilderStatement Fallen = MakeStatement(EKind::TargetDestroyed, ForceKey);
	FWorldBuilderTriggerRunner Watch({MakeTrigger(1, {Fallen}, {MakeStatement(EKind::PingPlace, Cause)})}, Ruins, Seed);
	Watch.Advance(1.f);
	Ruins.Living = 0;
	Watch.Advance(1.f);
	TestTrue(TEXT("The place of a ruin"), Ruins.Places.Num() == 1 && Ruins.Places[0] == Ruins.LastCause);

	// Dead by the time that somebody asks for it.
	FCauseWorld Deadly;
	FStatements Actions = {MakeWait(WaitSeconds)};
	Actions.Append(MakeBranch({MakeStatement(EKind::TargetIsAlive, Cause)}, {Destroy}, {MakeStatement(EKind::LoseMatch)}));
	FWorldBuilderTriggerRunner Late({MakeTrigger(1, {Enter}, Actions)}, Deadly, Seed);
	Deadly.Units = 1;
	Late.Advance(1.f);
	Deadly.Dead.Add(Deadly.LastCause);
	Late.Advance(LongSeconds);
	TestTrue(TEXT("The If sees that it is gone"), Deadly.Done == TArray<EKind>{EKind::LoseMatch});

	// No event, no unit.
	FCauseWorld Quiet;
	FWorldBuilderTriggerRunner Called({
		MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::RunTrigger, 2)}),
		MakeTrigger(2, {}, {Destroy, MakeStatement(EKind::WinMatch)})
	}, Quiet, Seed);
	Called.Advance(1.f);
	TestTrue(TEXT("A trigger that another one runs skips the action"), Quiet.Done == TArray<EKind>{EKind::WinMatch});
	return true;
}

#endif
