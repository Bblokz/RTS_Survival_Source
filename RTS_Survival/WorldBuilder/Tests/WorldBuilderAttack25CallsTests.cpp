// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on what the map check says about triggers that run each other and about units just created: exact cases and random programs, each of
// them judged and then played by the runner of a match.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCallCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerEditor.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack25CallsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using FTriggers = TArray<FWorldBuilderTrigger>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 First = 1;
	constexpr int32 Second = 2;
	constexpr int32 Third = 3;
	constexpr int32 NoId = 1;
	constexpr int32 YesId = 2;
	constexpr int32 ZeroId = 3;
	constexpr int32 PointKey = 12;
	constexpr float PauseSeconds = 30.f;
	constexpr float ShortestPause = 1.f;
	constexpr float ShortWait = 5.f;
	constexpr float LongWait = 40.f;
	constexpr float TwoMinutes = 120.f;
	constexpr float TenMinutes = 600.f;

	/** A match in which only triggers do something. It writes down which action of which trigger was done. */
	class FLogWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		struct FDone
		{
			int32 Trigger = INDEX_NONE;
			int32 Action = INDEX_NONE;
			EKind Kind = EKind::GiveResource;
		};

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement) override
		{
			constexpr int32 FirstMade = -300;
			Done.Add({Trigger, Action, Statement.Kind});
			return Statement.Kind == EKind::CreateUnits ? FirstMade - Done.Num() : INDEX_NONE;
		}

		TArray<FDone> Done;
	};

	/** @return Always and never as switches, and a number that is 0. */
	TArray<FWorldBuilderVariable> MakeVariables()
	{
		return {
			{NoId, TEXT("Never"), EWorldBuilderVariableType::YesNo, 0},
			{YesId, TEXT("Always"), EWorldBuilderVariableType::YesNo, 1},
			{ZeroId, TEXT("Wave"), EWorldBuilderVariableType::Number, 0}
		};
	}

	/** Plays a mission. @return How often each trigger has run. */
	TArray<int32> Play(const FTriggers& Triggers, FLogWorld& World, const float Seconds)
	{
		constexpr float LookSeconds = 0.5f;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, MakeVariables());
		for (float Now = 0.f; Now < Seconds; Now += LookSeconds)
		{
			Runner.Advance(LookSeconds);
		}
		TArray<int32> Runs;
		for (int32 Index = 0; Index < Triggers.Num(); ++Index)
		{
			Runs.Add(Runner.GetRuns(Index));
		}
		return Runs;
	}

	TArray<int32> Play(const FTriggers& Triggers, const float Seconds = TwoMinutes)
	{
		FLogWorld World;
		return Play(Triggers, World, Seconds);
	}

	/** @return Whether the check says that a trigger "makes itself run again and again, without end". */
	bool GetRunsItself(const FTriggers& Triggers, const int32 Id = First)
	{
		FWorldBuilderMission Mission;
		Mission.Triggers = Triggers;
		const FWorldBuilderTriggerIndex Index(Mission);
		return FWorldBuilderCallCheck(Mission, Index).GetRunsItself(*WorldBuilderTriggers::Find(Mission, Id));
	}

	bool GetIsSkippedByCheck(const FWorldBuilderTrigger& Caller, const FWorldBuilderTrigger& Called, const int32 Line)
	{
		return FWorldBuilderCallCheck::GetComesTooSoon(Called, Caller, {EWorldBuilderStatementRole::Action, Line});
	}

	/** @return For how many lines "Run a trigger" the check says that the other one skips the call. */
	int32 CountSkippedByCheck(const FWorldBuilderTrigger& Caller, const FWorldBuilderTrigger& Called)
	{
		int32 Count = 0;
		for (int32 Line = 0; Line < Caller.Actions.Num(); ++Line)
		{
			Count += Caller.Actions[Line].Kind == EKind::RunTrigger && GetIsSkippedByCheck(Caller, Called, Line) ? 1 : 0;
		}
		return Count;
	}

	FWorldBuilderStatement MakeRun(const int32 Id) { return MakeStatement(EKind::RunTrigger, Id); }
	FWorldBuilderStatement MakeGift() { return MakeStatement(EKind::GiveResource); }

	FWorldBuilderTrigger MakeAtStart(const FStatements& Actions)
	{
		return MakeTrigger(First, {MakeStatement(EKind::MatchStarts)}, Actions);
	}

	/** @return A trigger that can run again and again, with a shortest time between two runs. */
	FWorldBuilderTrigger MakeRepeating(FWorldBuilderTrigger Trigger, const float Pause = PauseSeconds)
	{
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = Pause;
		return Trigger;
	}

	FWorldBuilderTrigger MakeCalled(const FStatements& Actions = {MakeGift()})
	{
		return MakeRepeating(MakeTrigger(Second, {}, Actions));
	}

	FStatements MakeTimes(const int32 Rounds, const FStatements& Actions)
	{
		FWorldBuilderStatement Repeat = MakeStatement(EKind::RepeatTimes);
		Repeat.Number = Rounds;
		return MakeBlock(Repeat, Actions);
	}

	FStatements MakeEndless(const FStatements& Actions) { return MakeBlock(MakeStatement(EKind::RepeatForever), Actions); }

	FStatements Join(FStatements Lines, const FStatements& More)
	{
		Lines.Append(More);
		return Lines;
	}

	/** Plays ten minutes of a trigger with these actions, and compares it with what the check says about it. */
	void TestItself(FAutomationTestBase& Test, const TCHAR* const What, const FStatements& Actions, const bool bGoesOn,
	                const FTriggers& Others = {})
	{
		// Every one of these takes less than two minutes, so what goes on has more runs than this.
		constexpr int32 FewRuns = 3;
		FTriggers Triggers = {MakeRepeating(MakeAtStart(Actions))};
		Triggers.Append(Others);
		const int32 Runs = Play(Triggers, TenMinutes)[0];
		Test.TestEqual(FString::Printf(TEXT("%s: it goes on in the match, with %d runs in ten minutes"), What, Runs), Runs > FewRuns, bGoesOn);
		Test.TestEqual(FString::Printf(TEXT("%s: %d runs in ten minutes; the check says that it runs again and again, without end"), What, Runs),
		               GetRunsItself(Triggers), bGoesOn);
	}
}

/**
 * "Wait 40 seconds, run this trigger again, wait 5 seconds", with a pause of 30 seconds. The trigger is still busy with its last wait when the
 * call comes, so the call is lost and the trigger runs one time. The check says "Makes itself run again and again, without end".
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25BusySelfTest, "RTS.WorldBuilder.Attack25.RunsItselfAboveAWait",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25BusySelfTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	const FStatements Usual = {MakeWait(LongWait), MakeRun(First)};
	TestItself(*this, TEXT("The call is the last line"), Usual, true);
	TestItself(*this, TEXT("Below the call is one more action"), Join(Usual, {MakeGift()}), true);
	TestItself(*this, TEXT("Below the call is a wait"), Join(Usual, {MakeWait(ShortWait)}), false);

	const FWorldBuilderTrigger Back = MakeRepeating(MakeTrigger(Second, {}, {MakeRun(First)}), ShortestPause);
	const FStatements Through = {MakeWait(LongWait), MakeRun(Second)};
	TestItself(*this, TEXT("By way of another trigger"), Through, true, {Back});
	TestItself(*this, TEXT("By way of another trigger, with a wait below"), Join(Through, {MakeWait(ShortWait)}), false, {Back});
	return true;
}

/**
 * "Repeat 2 times: wait 5. Run this trigger again." These are 10 seconds, less than the pause of 30, so the match skips the call, exactly as with
 * "Wait 10 seconds". The check takes every wait in a loop, and one with a longest time, for longer than any pause.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25ShortLoopTest, "RTS.WorldBuilder.Attack25.RunsItselfBelowShortWaits",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25ShortLoopTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr int32 FewRounds = 2;
	constexpr int32 ManyRounds = 8;
	const FStatements Again = {MakeRun(First)};
	const FStatements Round = {MakeWait(ShortWait)};
	TestItself(*this, TEXT("Two waits of 5 s"), Join(Join(Round, Round), Again), false);
	TestItself(*this, TEXT("8 rounds of 5 s"), Join(MakeTimes(ManyRounds, Round), Again), true);
	TestItself(*this, TEXT("2 rounds of 5 s"), Join(MakeTimes(FewRounds, Round), Again), false);

	FWorldBuilderStatement Wait = MakeStatement(EKind::WaitUntil);
	Wait.Seconds = ShortWait;
	const FWorldBuilderStatement IsNever = MakeVariableLine(EKind::SwitchVariableIs, NoId, 0);
	TestItself(*this, TEXT("A wait for something that never comes, of at most 5 s"), Join(MakeBlock(Wait, {}, {IsNever}), Again), false);
	return true;
}

/**
 * "Run this trigger again" stands below "Next round", or below a loop without end. The match never gets there: the trigger runs once. The check
 * says that it makes itself run without end.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25UnreachedSelfTest, "RTS.WorldBuilder.Attack25.RunsItselfWhereTheMatchNeverComes",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25UnreachedSelfTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr int32 Rounds = 2;
	const FStatements Usual = {MakeWait(LongWait), MakeRun(First)};
	const FStatements Jumped = {MakeWait(LongWait), MakeStatement(EKind::NextRound), MakeRun(First)};
	TestItself(*this, TEXT("Without a loop"), Usual, true);
	TestItself(*this, TEXT("Below \"Next round\""), MakeTimes(Rounds, Jumped), false);
	TestItself(*this, TEXT("Below a loop without end"), Join(MakeEndless({MakeWait(LongWait)}), {MakeRun(First)}), false);
	return true;
}

/**
 * "Run B, wait 40, run B", and B has a pause of 30 seconds but waits 60 seconds itself. At the second call B is still busy, so it skips it. The
 * check only looks at the pause and says nothing; for a wait of 20 instead of 40 it does say that the call is skipped.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25BusyCalledTest, "RTS.WorldBuilder.Attack25.CallOfATriggerThatIsStillBusy",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25BusyCalledTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr float Minute = 60.f;
	constexpr int32 Calls = 2;
	const FWorldBuilderTrigger Caller = MakeAtStart({MakeRun(Second), MakeWait(LongWait), MakeRun(Second)});
	for (const bool bIsBusy : {false, true})
	{
		const FStatements Actions = bIsBusy ? FStatements{MakeGift(), MakeWait(Minute), MakeGift()} : FStatements{MakeGift()};
		const FWorldBuilderTrigger Called = MakeCalled(Actions);
		const TCHAR* const What = bIsBusy ? TEXT("B waits a minute") : TEXT("B is through at once");
		const int32 Lost = Calls - Play({Caller, Called})[1];
		TestEqual(FString::Printf(TEXT("%s: calls that the match skips"), What), Lost, bIsBusy ? 1 : 0);
		TestEqual(FString::Printf(TEXT("%s: calls of which the check says that they are skipped"), What), CountSkippedByCheck(Caller, Called), Lost);
	}
	return true;
}

/**
 * "Repeat 3 times: run B, wait 40, run B, wait 10", and B has a pause of 30 seconds. From the second round on the first line comes 10 seconds after
 * the last call of the round before, so B skips it every time. Written out without the loop the check says so; with the loop it says nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25SeamTest, "RTS.WorldBuilder.Attack25.CallRightAfterTheRoundBefore",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25SeamTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr int32 Rounds = 3;
	constexpr int32 CallsPerRound = 2;
	constexpr float Between = 10.f;
	constexpr float FiveMinutes = 300.f;
	const FStatements Round = {MakeRun(Second), MakeWait(LongWait), MakeRun(Second), MakeWait(Between)};
	const FWorldBuilderTrigger Written = MakeAtStart(Join(Join(Round, Round), Round));
	const FWorldBuilderTrigger Looped = MakeAtStart(MakeTimes(Rounds, Round));
	for (const FWorldBuilderTrigger* const Caller : {&Written, &Looped})
	{
		const TCHAR* const What = Caller == &Written ? TEXT("Written out") : TEXT("With a loop");
		const int32 Lost = Rounds * CallsPerRound - Play({*Caller, MakeCalled()}, FiveMinutes)[1];
		TestEqual(FString::Printf(TEXT("%s: calls that the match skips"), What), Lost, Rounds - 1);
		const int32 Told = CountSkippedByCheck(*Caller, MakeCalled());
		TestTrue(FString::Printf(TEXT("%s: %d calls are skipped, so the check says it of a line; it says it of %d"), What, Lost, Told), Told > 0);
	}
	return true;
}

/**
 * "Run B. Repeat 2 times: wait 10, run B, wait 40." The call of the first round comes 10 seconds after the one above the loop, so B skips it. The
 * check takes the wait of 10 seconds for longer than any pause, because it stands in a loop.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25FirstRoundTest, "RTS.WorldBuilder.Attack25.CallInTheFirstRoundOfALoop",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25FirstRoundTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr int32 Rounds = 2;
	constexpr float Between = 10.f;
	const FStatements Call = {MakeRun(Second)};
	const FStatements Round = {MakeWait(Between), MakeRun(Second), MakeWait(LongWait)};
	const FWorldBuilderTrigger Written = MakeAtStart(Join(Join(Call, Round), Round));
	const FWorldBuilderTrigger Looped = MakeAtStart(Join(Call, MakeTimes(Rounds, Round)));
	for (const FWorldBuilderTrigger* const Caller : {&Written, &Looped})
	{
		const TCHAR* const What = Caller == &Written ? TEXT("Written out") : TEXT("With a loop");
		const int32 Lost = Rounds + 1 - Play({*Caller, MakeCalled()})[1];
		TestEqual(FString::Printf(TEXT("%s: calls that the match skips"), What), Lost, 1);
		TestEqual(FString::Printf(TEXT("%s: lines of which the check says that the call is skipped"), What),
		          CountSkippedByCheck(*Caller, MakeCalled()), Lost);
	}
	return true;
}

/**
 * "Repeat without end: run B, wait 5." The check warns that B skips the calls. Then the player adds "Next round" and below it "Leave the loop", which
 * the match never gets to: nothing changes in the match, but the warning goes away.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25UnreachedLeaveTest, "RTS.WorldBuilder.Attack25.LeaveTheLoopBelowNextRound",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25UnreachedLeaveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	const FStatements Round = {MakeRun(Second), MakeWait(ShortWait)};
	const FWorldBuilderTrigger Usual = MakeAtStart(MakeEndless(Round));
	const FStatements Jumps = {MakeStatement(EKind::NextRound), MakeStatement(EKind::LeaveLoop)};
	const FWorldBuilderTrigger WithJumps = MakeAtStart(MakeEndless(Join(Round, Jumps)));
	TestEqual(TEXT("Runs of B with the two lines, as without them"), Play({WithJumps, MakeCalled()})[1], Play({Usual, MakeCalled()})[1]);
	TestEqual(TEXT("Lines of which the check says that the call is skipped, without the two lines"), CountSkippedByCheck(Usual, MakeCalled()), 1);
	TestEqual(TEXT("Lines of which the check says that the call is skipped, with the two lines"), CountSkippedByCheck(WithJumps, MakeCalled()), 1);
	return true;
}

namespace WorldBuilderAttack25CallsPrivate
{
	/** Makes random actions that call another trigger, with a gift in front of each call to see where it was. */
	class FCallMaker
	{
	public:
		explicit FCallMaker(FRandomStream& Random)
			: M_Random(Random)
		{
		}

		FStatements MakeLines(const int32 Depth)
		{
			constexpr int32 MostParts = 4;
			FStatements Lines;
			for (int32 Left = M_Random.RandRange(1, MostParts); Left > 0; --Left)
			{
				Lines.Append(MakePart(Depth));
			}
			return Lines;
		}

	private:
		FStatements MakePart(const int32 Depth)
		{
			constexpr int32 MostDepth = 2;
			constexpr int32 LastPart = 9;
			constexpr int32 BlockFrom = 8;
			constexpr int32 CallFrom = 4;
			constexpr int32 JumpFrom = 3;
			const int32 Part = M_Random.RandRange(0, LastPart);
			if (Part >= BlockFrom && Depth < MostDepth)
			{
				constexpr int32 MostRounds = 3;
				const FStatements Round = MakeLines(Depth + 1);
				// One loop without end inside another would never let the outer one have a second round.
				const bool bIsEndless = Depth == 0 && M_Random.RandRange(0, 1) == 0;
				return bIsEndless ? MakeEndless(Join({MakeWait(ShortWait)}, Round)) : MakeTimes(M_Random.RandRange(1, MostRounds), Round);
			}
			if (Part >= CallFrom)
			{
				return {MakeGift(), MakeRun(Second)};
			}
			if (Part == JumpFrom && Depth > 0)
			{
				return {MakeStatement(M_Random.RandRange(0, 1) == 0 ? EKind::NextRound : EKind::LeaveLoop)};
			}
			constexpr int32 MostWaits = 8;
			return {MakeWait(ShortWait * static_cast<float>(M_Random.RandRange(1, MostWaits)))};
		}

		FRandomStream& M_Random;
	};

	/** @return The lines of a trigger in short words. */
	FString Describe(const FWorldBuilderTrigger& Trigger)
	{
		TArray<FString> Lines;
		for (const FWorldBuilderStatement& Each : Trigger.Actions)
		{
			const FString Name = WorldBuilderStatements::Get(Each.Kind).Name.ToString();
			const FString Seconds = Each.Kind == EKind::Wait ? FString::Printf(TEXT(" %.0f"), Each.Seconds) : FString();
			const FString Rounds = Each.Kind == EKind::RepeatTimes ? FString::Printf(TEXT(" %d"), Each.Number) : FString();
			const FString Variable = Each.VariableId == INDEX_NONE ? FString() : FString::Printf(TEXT(" of variable %d"), Each.VariableId);
			Lines.Add(FString::Printf(TEXT("%d %s"), Lines.Num(), *Name) + Seconds + Rounds + Variable
				+ (Each.Numbers.IsEmpty() ? TEXT("") : TEXT(" calculated")));
		}
		return FString::Join(Lines, TEXT("; "));
	}

	/** Keeps the shortest program that shows a fault. */
	struct FFaults
	{
		void Add(const FString& Text)
		{
			++Count;
			Shortest = Shortest.IsEmpty() || Text.Len() < Shortest.Len() ? Text : Shortest;
		}

		int32 Count = 0;
		FString Shortest;
	};

	/** @return Of each line with a call how often the other trigger did not run for it; no entry for a line that never had its turn. */
	TMap<int32, int32> FindLost(const FWorldBuilderTrigger& Caller)
	{
		constexpr float FiveMinutes = 300.f;
		FLogWorld World;
		(void)Play({Caller, MakeCalled()}, World, FiveMinutes);
		TMap<int32, int32> Lost;
		for (int32 Index = 0; Index < World.Done.Num(); ++Index)
		{
			if (World.Done[Index].Trigger != 0)
			{
				continue;
			}
			const bool bHasRun = World.Done.IsValidIndex(Index + 1) && World.Done[Index + 1].Trigger == 1;
			// The call stands below the gift.
			Lost.FindOrAdd(World.Done[Index].Action + 1) += bHasRun ? 0 : 1;
		}
		return Lost;
	}
}

/**
 * Random loops, waits and calls. When the check says that B "cannot run again within 30 s, so it skips this call", then B skips it at least one time.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25RandomCallsTest, "RTS.WorldBuilder.Attack25.SkippedCallsInRandomLoops",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25RandomCallsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr int32 Programs = 700;
	FRandomStream Random(Seed);
	FFaults Wrong;
	int32 Right = 0;
	int32 Untold = 0;
	for (int32 Program = 0; Program < Programs; ++Program)
	{
		const FWorldBuilderTrigger Caller = MakeAtStart(FCallMaker(Random).MakeLines(0));
		for (const TPair<int32, int32>& Line : FindLost(Caller))
		{
			const bool bIsTold = GetIsSkippedByCheck(Caller, MakeCalled(), Line.Key);
			Right += bIsTold && Line.Value > 0 ? 1 : 0;
			Untold += not bIsTold && Line.Value > 0 ? 1 : 0;
			if (bIsTold && Line.Value == 0)
			{
				Wrong.Add(FString::Printf(TEXT("line %d of program %d: "), Line.Key, Program) + Describe(Caller));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Seed %d: %d lines are skipped and the check says so, %d are skipped without a word"), Seed, Right, Untold));
	TestTrue(TEXT("The programs have calls that are skipped"), Right > 0);
	TestEqual(FString::Printf(TEXT("Seed %d: calls that always work, of which the check says that they are skipped; such as %s"), Seed,
	                          *Wrong.Shortest), Wrong.Count, 0);
	return true;
}

namespace WorldBuilderAttack25CallsPrivate
{
	/** A trigger that runs others, each after a rest that is counted from its own start. */
	struct FNode
	{
		float Pause = ShortestPause;
		// Rest and id, in the order of the rests.
		TArray<TPair<float, int32>> Calls;
	};

	FTriggers MakeTriggers(const TArray<FNode>& Nodes)
	{
		FTriggers Triggers;
		for (const FNode& Node : Nodes)
		{
			FStatements Actions = {MakeGift()};
			float Now = 0.f;
			for (const TPair<float, int32>& Call : Node.Calls)
			{
				if (Call.Key > Now)
				{
					Actions.Add(MakeWait(Call.Key - Now));
				}
				Now = Call.Key;
				Actions.Add(MakeRun(Call.Value));
			}
			FStatements Events;
			if (Triggers.IsEmpty())
			{
				Events.Add(MakeStatement(EKind::MatchStarts));
			}
			Triggers.Add(MakeRepeating(MakeTrigger(Triggers.Num() + 1, Events, Actions), Node.Pause));
		}
		return Triggers;
	}
}

/**
 * Four triggers run the first one again, 11 seconds after it, and its pause is 10. The way with the long wait begins with a detour, and a quicker
 * way comes to the same trigger first. The check drops the detour, and says of the first trigger nothing, while it does run without end.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25DetourTest, "RTS.WorldBuilder.Attack25.CircleThatBeginsWithADetour",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25DetourTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr int32 X = 2;
	constexpr int32 Y = 3;
	constexpr int32 Z = 4;
	constexpr int32 Slow = 5;
	constexpr float Pause = 10.f;
	constexpr float Back = 2.f;
	constexpr float Quick = 5.f;
	constexpr float Long = 9.f;
	constexpr int32 FewRuns = 3;
	const auto Make = [](const bool bHasQuickWay)
	{
		TArray<FNode> Nodes = {
			{Pause, {{0.f, X}, {0.f, Y}}}, {ShortestPause, {{Back, First}}}, {ShortestPause, {{0.f, Z}}}, {ShortestPause, {{0.f, Slow}}},
			{ShortestPause, {{Long, X}}}
		};
		if (bHasQuickWay)
		{
			Nodes[X - 1].Calls.Add({Quick, Slow});
		}
		return MakeTriggers(Nodes);
	};
	for (const bool bHasQuickWay : {false, true})
	{
		const TCHAR* const What = bHasQuickWay ? TEXT("With a second, quicker way") : TEXT("With one way");
		const FTriggers Triggers = Make(bHasQuickWay);
		const int32 Runs = Play(Triggers, TenMinutes)[0];
		TestTrue(FString::Printf(TEXT("%s: the first trigger goes on in the match, with %d runs in ten minutes"), What, Runs), Runs > FewRuns);
		TestTrue(FString::Printf(TEXT("%s: the check says that it runs again and again, without end"), What), GetRunsItself(Triggers));
	}
	return true;
}

namespace WorldBuilderAttack25CallsPrivate
{
	/** Creates units, as many as a variable says when it is calculated; the variable is 0. */
	FWorldBuilderStatement MakeCreate(const bool bIsCalculated)
	{
		FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, PointKey);
		Create.UnitId = TEXT("test_unit");
		if (bIsCalculated)
		{
			FWorldBuilderNumberStep Step;
			Step.Source = MakeStatement(EKind::NumberInVariable, ZeroId);
			(void)WorldBuilderNumbers::Add(Create, EWorldBuilderField::Number, Step);
		}
		return Create;
	}

	FWorldBuilderStatement MakeOrder() { return MakeStatement(EKind::OrderStop, WorldBuilderFields::JustCreated); }

	/** @return Of each order how often it had its turn without units: the gift in front of it is given, and the order is not. */
	TMap<int32, int32> FindOrdersWithoutUnits(const FWorldBuilderTrigger& Trigger)
	{
		FLogWorld World;
		(void)Play({Trigger}, World, ShortWait);
		TMap<int32, int32> Missing;
		for (int32 Index = 0; Index < World.Done.Num(); ++Index)
		{
			if (World.Done[Index].Kind != EKind::GiveResource)
			{
				continue;
			}
			const int32 Order = World.Done[Index].Action + 1;
			const bool bIsGiven = World.Done.IsValidIndex(Index + 1) && World.Done[Index + 1].Action == Order;
			Missing.FindOrAdd(Order) += bIsGiven ? 0 : 1;
		}
		return Missing;
	}

	bool GetHasQuestionMark(const FWorldBuilderTrigger& Trigger, const int32 Line)
	{
		constexpr bool bIsPlace = true;
		FWorldBuilderMission Mission;
		Mission.Variables = MakeVariables();
		Mission.Triggers = {Trigger};
		const FWorldBuilderTrigger& Each = Mission.Triggers[0];
		return WorldBuilderEventValues::GetCanBeUnknown(Mission, Each, WorldBuilderFields::JustCreated, not bIsPlace, &Each.Actions[Line]);
	}

	/** Checks the only order in these lines: the match skips it, and the editor has to say that this can happen. */
	void TestMissing(FAutomationTestBase& Test, const TCHAR* const What, const FStatements& Lines)
	{
		const FWorldBuilderTrigger Trigger = MakeAtStart(Lines);
		const int32 Line = Lines.IndexOfByPredicate([](const FWorldBuilderStatement& Each) { return Each.Kind == EKind::OrderStop; });
		const int32 Missing = FindOrdersWithoutUnits(Trigger).FindRef(Line);
		Test.TestTrue(FString::Printf(TEXT("%s: the match skips the order, %d times"), What, Missing), Missing > 0);
		Test.TestTrue(FString::Printf(TEXT("%s: the editor says that the units just created can be missing"), What),
		              GetHasQuestionMark(Trigger, Line));
	}
}

/**
 * "Create tanks. Repeat 2 times: stop the units just created, create as many soldiers as the variable says." With 0 in the variable the second
 * round has no units just created, and the match skips the order. The editor only looks at the lines above the order, and shows no question mark.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25LastRoundTest, "RTS.WorldBuilder.Attack25.UnitsJustCreatedInTheRoundBefore",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25LastRoundTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr int32 Rounds = 2;
	const FStatements Order = {MakeGift(), MakeOrder()};
	const FStatements Tanks = {MakeCreate(false)};
	const FStatements Nobody = {MakeCreate(true)};
	TestMissing(*this, TEXT("Written out"), Join(Join(Tanks, Nobody), Order));
	TestMissing(*this, TEXT("Created at the end of the round before"), Join(Tanks, MakeTimes(Rounds, Join(Order, Nobody))));

	const FWorldBuilderStatement IsAlways = MakeVariableLine(EKind::SwitchVariableIs, YesId, 0);
	const FStatements Leaves = MakeBranch({IsAlways}, Join(Nobody, {MakeStatement(EKind::LeaveLoop)}));
	TestMissing(*this, TEXT("\"Leave the loop\" above the line that creates units"),
	            Join(Join(Tanks, MakeTimes(Rounds, Join(Leaves, Tanks))), Order));
	return true;
}

namespace WorldBuilderAttack25CallsPrivate
{
	/** Makes random blocks with lines that create units, or nobody, and orders to the units just created. */
	class FUnitMaker
	{
	public:
		explicit FUnitMaker(FRandomStream& Random)
			: M_Random(Random)
		{
		}

		FStatements MakeLines(const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostParts = 3;
			constexpr int32 OneIsOff = 12;
			FStatements Lines;
			for (int32 Left = M_Random.RandRange(1, MostParts); Left > 0; --Left)
			{
				FStatements Part = MakePart(Depth, bIsInLoop);
				Part[0].bIsEnabled = Part[0].Kind == EKind::GiveResource || M_Random.RandRange(1, OneIsOff) > 1;
				Lines.Append(Part);
			}
			return Lines;
		}

	private:
		FStatements MakePart(const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostDepth = 3;
			constexpr int32 MostRounds = 3;
			constexpr int32 LastPart = 9;
			constexpr bool bIsLoop = true;
			const int32 Part = M_Random.RandRange(0, LastPart);
			switch (Depth < MostDepth ? Part : Part / 2)
			{
			case 0:
			case 1: return {MakeCreate(false)};
			case 2: return {MakeCreate(true)};
			case 3: return bIsInLoop ? FStatements{MakeStatement(M_Random.RandRange(0, 1) == 0 ? EKind::NextRound : EKind::LeaveLoop)}
				: FStatements{MakeCreate(false)};
			case 6: return MakeTimes(M_Random.RandRange(1, MostRounds), MakeLines(Depth + 1, bIsLoop));
			case 7:
			case 8:
			{
				const FWorldBuilderStatement Ask = MakeVariableLine(EKind::SwitchVariableIs, M_Random.RandRange(0, 1) == 0 ? NoId : YesId, 0);
				const FStatements Then = MakeLines(Depth + 1, bIsInLoop);
				return MakeBranch({Ask}, Then, MakeLines(Depth + 1, bIsInLoop));
			}
			default: return {MakeGift(), MakeOrder()};
			}
		}

		FRandomStream& M_Random;
	};
}

/**
 * Units are created, or nobody is, in all kinds of If and loops, and orders anywhere else go to "the units just created". When the editor shows no
 * question mark at such an order, the units are there every time.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25JustCreatedTest, "RTS.WorldBuilder.Attack25.UnitsJustCreatedInRandomBlocks",
	WorldBuilderAttack25CallsPrivate::Flags)

bool FWorldBuilderAttack25JustCreatedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25CallsPrivate;
	constexpr int32 Programs = 2000;
	constexpr bool bIsInLoop = false;
	FRandomStream Random(Seed);
	FFaults Wrong;
	int32 There = 0;
	int32 Told = 0;
	for (int32 Program = 0; Program < Programs; ++Program)
	{
		const FWorldBuilderTrigger Trigger = MakeAtStart(FUnitMaker(Random).MakeLines(0, bIsInLoop));
		for (const TPair<int32, int32>& Order : FindOrdersWithoutUnits(Trigger))
		{
			const bool bIsTold = Order.Value > 0 && GetHasQuestionMark(Trigger, Order.Key);
			There += Order.Value == 0 ? 1 : 0;
			Told += bIsTold ? 1 : 0;
			if (Order.Value > 0 && not bIsTold)
			{
				Wrong.Add(FString::Printf(TEXT("line %d of program %d: "), Order.Key, Program) + Describe(Trigger));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("The programs have both cases: %d orders to units, %d to nobody with a question mark"), There, Told),
	         There > 0 && Told > 0);
	TestEqual(FString::Printf(TEXT("Seed %d: orders that the match skips without a question mark, such as %s"), Seed, *Wrong.Shortest),
	          Wrong.Count, 0);
	return true;
}

#endif
