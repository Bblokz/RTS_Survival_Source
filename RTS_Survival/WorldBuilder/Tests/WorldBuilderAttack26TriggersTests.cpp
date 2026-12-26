// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on what the editor says about loops, waits, calls and created units: each trigger is judged and then played by the runner of a match.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCallCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderUnknownValues.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerLog.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack26TriggersPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using FTriggers = TArray<FWorldBuilderTrigger>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 First = 1;
	constexpr int32 Second = 2;
	constexpr int32 Third = 3;
	constexpr int32 AlarmId = 1;
	constexpr int32 PointKey = 12;
	constexpr int32 MadeId = 4;
	constexpr float PauseSeconds = 30.f;
	constexpr float ShortWait = 5.f;

	/** A match in which only triggers do something. */
	class FQuietWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			constexpr int32 FirstMade = -300;
			Done.Add(Statement.Kind);
			return Statement.Kind == EKind::CreateUnits ? FirstMade - Done.Num() : INDEX_NONE;
		}

		int32 CountDone(const EKind Kind) const
		{
			return Done.FilterByPredicate([Kind](const EKind Each) { return Each == Kind; }).Num();
		}

		TArray<EKind> Done;
	};

	struct FPlayed
	{
		TArray<int32> Runs;
		FQuietWorld World;
		// Actions of the first trigger that were skipped because a value was unknown.
		int32 Skipped = 0;
	};

	struct FMission
	{
		explicit FMission(const FTriggers& Triggers, const int32 Alarm = 0)
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			  , Catalog(NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			constexpr float Minutes = 5.f;
			Document->Header.Type = EWorldBuilderMapType::Mission;
			FWorldBuilderObjective& Objective = Document->Mission.Objectives.AddDefaulted_GetRef();
			Objective.Kind = EWorldBuilderObjectiveKind::Survive;
			Objective.Title = TEXT("Attack 26");
			Objective.Minutes = Minutes;
			Document->Mission.Variables = {{AlarmId, TEXT("Alarm"), EWorldBuilderVariableType::YesNo, Alarm}};
			Document->Mission.Triggers = Triggers;
		}

		/** @return What the check says about a trigger, in one line. */
		FString JoinRemarks(const int32 TriggerId) const
		{
			TArray<FString> Remarks;
			for (const FWorldBuilderTriggerIssue& Issue : WorldBuilderTriggerCheck::Find(*Document, *Catalog))
			{
				if (Issue.TriggerId == TriggerId)
				{
					Remarks.Add(Issue.Issue.Text.ToString());
				}
			}
			return Remarks.IsEmpty() ? FString(TEXT("nothing")) : FString::Join(Remarks, TEXT(" | "));
		}

		/** @return What the question mark beside an action of the first trigger says. */
		FString Explain(const int32 Line) const
		{
			const FWorldBuilderTrigger& Trigger = Document->Mission.Triggers[0];
			const FText Says = WorldBuilderUnknownValues::ExplainLine(*Document, *Catalog, Trigger, Trigger.Actions[Line]);
			return Says.ToString().Replace(TEXT("\n"), TEXT(" "));
		}

		FPlayed Play(const float Seconds = 120.f) const
		{
			constexpr float LookSeconds = 0.5f;
			const FWorldBuilderMission& Mission = Document->Mission;
			FPlayed Played;
			FWorldBuilderTriggerRunner Runner(Mission.Triggers, Played.World, Seed, Mission.Variables);
			for (float Now = 0.f; Now < Seconds; Now += LookSeconds)
			{
				Runner.Advance(LookSeconds);
			}
			for (int32 Index = 0; Index < Mission.Triggers.Num(); ++Index)
			{
				Played.Runs.Add(Runner.GetRuns(Index));
			}
			Played.Skipped = Runner.GetSkipped(0);
			return Played;
		}

		TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderCatalog* Catalog;
	};

	FWorldBuilderStatement MakeRun(const int32 Id) { return MakeStatement(EKind::RunTrigger, Id); }
	FWorldBuilderStatement MakeGift() { return MakeStatement(EKind::GiveResource); }

	FWorldBuilderTrigger MakeAtStart(const FStatements& Actions)
	{
		return MakeTrigger(First, {MakeStatement(EKind::MatchStarts)}, Actions);
	}

	/** @return A trigger without an event that others can run again after its pause. */
	FWorldBuilderTrigger MakeCalled()
	{
		FWorldBuilderTrigger Called = MakeTrigger(Second, {}, {MakeGift()});
		Called.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Called.PauseSeconds = PauseSeconds;
		return Called;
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

	/** Checks a mission in which the second trigger only runs when these lines of the first one get to "Run a trigger". */
	void TestReached(FAutomationTestBase& Test, const TCHAR* const What, const FStatements& Lines, const bool bIsReached)
	{
		FWorldBuilderTrigger Never = MakeTrigger(Third, {MakeStatement(EKind::MatchStarts)}, {MakeGift()});
		Never.bIsInitiallyOn = false;
		const FMission Mission({MakeAtStart(Lines), MakeTrigger(Second, {}, {MakeGift()}), Never});
		if (not Test.TestEqual(FString::Printf(TEXT("%s: the other trigger runs in the match"), What), Mission.Play().Runs[1] > 0, bIsReached))
		{
			return;
		}
		const FString Remarks = Mission.JoinRemarks(Second);
		const bool bIsSilent = Remarks == TEXT("nothing");
		const TCHAR* const Expected = bIsReached ? TEXT("does run. Expected nothing about it") : TEXT("can never run. Expected a remark about it");
		Test.TestTrue(FString::Printf(TEXT("%s: the other trigger %s, the check says: %s"), What, Expected, *Remarks), bIsSilent == bIsReached);
	}

	/** @return For how many of these lines "Run a trigger" the check says that the call is skipped. */
	int32 CountTooSoon(const FWorldBuilderTrigger& Caller, const FWorldBuilderTrigger& Called)
	{
		int32 Count = 0;
		for (int32 Line = 0; Line < Caller.Actions.Num(); ++Line)
		{
			const bool bIsCall = Caller.Actions[Line].Kind == EKind::RunTrigger;
			const FWorldBuilderStatementPlace Place = {EWorldBuilderStatementRole::Action, Line};
			Count += bIsCall && FWorldBuilderCallCheck::GetComesTooSoon(Called, Caller, Place) ? 1 : 0;
		}
		return Count;
	}

	/** Checks that units are always there for the last line of these, and that the editor does not say otherwise. */
	void TestAlwaysThere(FAutomationTestBase& Test, const TCHAR* const What, const FStatements& Lines)
	{
		for (const int32 Alarm : {0, 1})
		{
			const FMission Mission({MakeAtStart(Lines)}, Alarm);
			const FPlayed Played = Mission.Play(ShortWait);
			Test.TestEqual(FString::Printf(TEXT("%s, alarm %d: orders that the match skips"), What, Alarm), Played.Skipped, 0);
			Test.TestEqual(FString::Printf(TEXT("%s, alarm %d: orders that are given"), What, Alarm), Played.World.CountDone(EKind::OrderStop), 1);
		}
		const FMission Mission({MakeAtStart(Lines)});
		const FString Says = Mission.Explain(Lines.Num() - 1);
		Test.TestTrue(FString::Printf(TEXT("%s: the units are there every time. Expected no question mark, it says: %s"), What, *Says),
		              Says.IsEmpty());
	}

	FWorldBuilderStatement MakeCreate(const int32 Id = MadeId)
	{
		FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, PointKey);
		Create.UnitId = TEXT("test_unit");
		Create.EventId = Id;
		return Create;
	}
}

/**
 * A loop runs another trigger every 5 seconds, and that one has a pause of 30. The check says that it skips these calls. Then the player tries
 * "Leave the loop" in it and turns that line off again: the calls are lost as before, but the warning stays away.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26LeaveOffTest, "RTS.WorldBuilder.Attack26.LeaveTheLoopThatIsOff",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26LeaveOffTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	const FStatements Round = {MakeRun(Second), MakeWait(ShortWait)};
	FWorldBuilderStatement Off = MakeStatement(EKind::LeaveLoop);
	Off.bIsEnabled = false;
	const FMission Usual({MakeAtStart(MakeEndless(Round)), MakeCalled()});
	const FMission WithOff({MakeAtStart(MakeEndless(Join(Round, {Off}))), MakeCalled()});
	TestEqual(TEXT("A line that is off changes nothing in the match: runs of the other trigger"), WithOff.Play().Runs[1], Usual.Play().Runs[1]);
	const FString Expected = Usual.JoinRemarks(First);
	TestNotEqual(TEXT("The check warns for calls within the pause"), Expected, FString(TEXT("nothing")));
	TestEqual(TEXT("What the check says with a \"Leave the loop\" that is off"), WithOff.JoinRemarks(First), Expected);
	return true;
}

/**
 * "If Brutal, then wait a minute, else run this trigger again", with a pause of 30 seconds. The wait is in Then, so the call in Else always comes
 * at once and is lost: the trigger runs one time. The check adds up the wait, and says that the trigger makes itself run without end.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26OtherWaitTest, "RTS.WorldBuilder.Attack26.WaitInThenAndCallInElse",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26OtherWaitTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	constexpr float Minute = 60.f;
	FWorldBuilderStatement IsBrutal = MakeStatement(EKind::DifficultyIsAtLeast);
	IsBrutal.Difficulty = ERTSGameDifficulty::Brutal;
	const auto Make = [&IsBrutal](const FStatements& Then)
	{
		FWorldBuilderTrigger Trigger = MakeAtStart(MakeBranch({IsBrutal}, Then, {MakeRun(First)}));
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = PauseSeconds;
		return FMission({Trigger});
	};
	const FMission Usual = Make({MakeGift()});
	const FMission Waits = Make({MakeGift(), MakeWait(Minute)});
	TestEqual(TEXT("Runs without the wait"), Usual.Play().Runs[0], 1);
	TestEqual(TEXT("Runs with a wait in Then"), Waits.Play().Runs[0], 1);
	const FString Expected = Usual.JoinRemarks(First);
	TestNotEqual(TEXT("Without the wait the check says that the call is skipped"), Expected, FString(TEXT("nothing")));
	TestEqual(TEXT("The wait is in Then and the call in Else, so the check says the same as without it"), Waits.JoinRemarks(First), Expected);
	return true;
}

/**
 * In a loop "Run a trigger" stands below "Next round" or "Leave the loop", which are in no If. The match never gets to that line. For a line
 * below a loop without end the check says that the other trigger can never happen; here it says nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26BehindJumpTest, "RTS.WorldBuilder.Attack26.ActionBelowNextRound",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26BehindJumpTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	constexpr int32 Rounds = 3;
	const FWorldBuilderStatement Next = MakeStatement(EKind::NextRound);
	const FWorldBuilderStatement Leave = MakeStatement(EKind::LeaveLoop);
	TestReached(*this, TEXT("In a loop"), MakeTimes(Rounds, {MakeWait(ShortWait), MakeRun(Second)}), true);
	TestReached(*this, TEXT("Above \"Next round\""), MakeTimes(Rounds, {MakeRun(Second), Next}), true);
	FWorldBuilderStatement IsBrutal = MakeStatement(EKind::DifficultyIsAtLeast);
	IsBrutal.Difficulty = ERTSGameDifficulty::Brutal;
	const FStatements Sometimes = MakeBranch({IsBrutal}, {Next}, {MakeGift()});
	TestReached(*this, TEXT("Below a \"Next round\" in an If"), MakeTimes(Rounds, Join(Sometimes, {MakeRun(Second)})), true);
	TestReached(*this, TEXT("Below \"Next round\""), MakeTimes(Rounds, {MakeWait(ShortWait), Next, MakeRun(Second)}), false);
	TestReached(*this, TEXT("Below \"Leave the loop\""), MakeTimes(Rounds, {MakeWait(ShortWait), Leave, MakeRun(Second)}), false);
	return true;
}

/**
 * A loop without end is left by "Leave the loop", so the check takes the lines below the loop for possible. But the match never gets to that
 * "Leave the loop": it stands below "Next round", or below a wait for a trigger that never runs. The lines below the loop never come.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26NeverLeftTest, "RTS.WorldBuilder.Attack26.LoopWhoseWayOutIsNeverReached",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26NeverLeftTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	const FWorldBuilderStatement Leave = MakeStatement(EKind::LeaveLoop);
	const FStatements Below = {MakeRun(Second)};
	TestReached(*this, TEXT("Below a loop that is left"), Join(MakeEndless({MakeWait(ShortWait), Leave}), Below), true);
	const FStatements Skipped = MakeEndless({MakeWait(ShortWait), MakeStatement(EKind::NextRound), Leave});
	TestReached(*this, TEXT("Way out below \"Next round\""), Join(Skipped, Below), false);

	FWorldBuilderStatement Wait = MakeStatement(EKind::WaitUntil);
	Wait.Seconds = 0.f;
	const FStatements Hopeless = MakeBlock(Wait, {}, {MakeStatement(EKind::TriggerHasRun, Third)});
	TestReached(*this, TEXT("Way out below a wait for a trigger that never runs"), Join(MakeEndless(Join(Hopeless, {Leave})), Below), false);
	const FStatements InIf = MakeBranch({MakeStatement(EKind::TriggerHasRun, Third)}, {Leave});
	TestReached(*this, TEXT("Way out in an If about a trigger that never runs"),
	            Join(MakeEndless(Join({MakeWait(ShortWait)}, InIf)), Below), false);
	return true;
}

/**
 * "Give resources, next round, wait 5 seconds" in a loop without end. The wait is never reached, so the gift is given hundreds of times each
 * second. Without the wait the check warns for exactly that; a wait that is never reached takes the warning away.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26NoRestTest, "RTS.WorldBuilder.Attack26.WaitBelowNextRound",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26NoRestTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	constexpr float PlaySeconds = 5.f;
	constexpr int32 Many = 100;
	const FWorldBuilderStatement Next = MakeStatement(EKind::NextRound);
	const FMission Rests({MakeAtStart(MakeEndless({MakeGift(), MakeWait(1.f)}))});
	TestTrue(TEXT("With a wait there are few gifts"), Rests.Play(PlaySeconds).World.CountDone(EKind::GiveResource) < Many);
	TestEqual(TEXT("With a wait the check says"), Rests.JoinRemarks(First), FString(TEXT("nothing")));

	const FMission Runs({MakeAtStart(MakeEndless({MakeGift(), Next}))});
	const FMission Hidden({MakeAtStart(MakeEndless({MakeGift(), Next, MakeWait(1.f)}))});
	const FString Expected = Runs.JoinRemarks(First);
	TestNotEqual(TEXT("Without a wait the check warns"), Expected, FString(TEXT("nothing")));
	const int32 Gifts = Hidden.Play(PlaySeconds).World.CountDone(EKind::GiveResource);
	if (TestTrue(FString::Printf(TEXT("The wait is never reached: %d gifts in %.0f seconds"), Gifts, PlaySeconds), Gifts > Many))
	{
		TestNotEqual(TEXT("With a wait that is never reached the check warns too, and does not say"), Hidden.JoinRemarks(First),
		             FString(TEXT("nothing")));
	}
	return true;
}

/**
 * "Run B, wait 20, run B, wait 20, run B", and B has a pause of 30 seconds. The second call is lost and the third one works, 40 seconds after the
 * only run. The check says of both lines: "cannot run again within 30 s, so it skips this call".
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26ThirdCallTest, "RTS.WorldBuilder.Attack26.CallAfterACallThatWasSkipped",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26ThirdCallTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	constexpr float Between = 20.f;
	constexpr int32 Calls = 3;
	const FWorldBuilderStatement Run = MakeRun(Second);
	const FWorldBuilderTrigger Caller = MakeAtStart({Run, MakeWait(Between), Run, MakeWait(Between), Run});
	const int32 Lost = Calls - FMission({Caller, MakeCalled()}).Play().Runs[1];
	TestEqual(TEXT("Calls that the match skips"), Lost, 1);
	TestEqual(TEXT("Calls of which the check says that they are skipped"), CountTooSoon(Caller, MakeCalled()), Lost);
	return true;
}

/**
 * "Repeat 2 times: wait 40, run B. Then run B." The last call comes right after the one of the second round, so B skips it. Written out without the
 * loop the check says so; with the loop it says nothing, although a loop of 2 rounds surely runs.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26AfterLoopTest, "RTS.WorldBuilder.Attack26.CallRightBelowALoopOfCalls",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26AfterLoopTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	constexpr float Between = 40.f;
	constexpr int32 Rounds = 2;
	constexpr int32 Calls = Rounds + 1;
	const FWorldBuilderStatement Run = MakeRun(Second);
	const FStatements Round = {MakeWait(Between), Run};
	const FWorldBuilderTrigger Written = MakeAtStart(Join(Join(Round, Round), {Run}));
	const FWorldBuilderTrigger Looped = MakeAtStart(Join(MakeTimes(Rounds, Round), {Run}));
	for (const FWorldBuilderTrigger* const Caller : {&Written, &Looped})
	{
		const TCHAR* const What = Caller == &Written ? TEXT("written out") : TEXT("with a loop");
		const int32 Lost = Calls - FMission({*Caller, MakeCalled()}).Play().Runs[1];
		TestEqual(FString::Printf(TEXT("Calls that the match skips, %s"), What), Lost, 1);
		TestEqual(FString::Printf(TEXT("Lines of which the check says that the call is skipped, %s"), What), CountTooSoon(*Caller, MakeCalled()),
		          Lost);
	}
	return true;
}

/**
 * "If the alarm is on, create tanks, else create soldiers. Stop the units just created." Whatever the alarm says, there are units. The question
 * mark says "Skipped when: The units just created: did not come", and the editor asks for something to take instead.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26BothSidesTest, "RTS.WorldBuilder.Attack26.UnitsCreatedInThenAndInElse",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26BothSidesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	constexpr int32 OtherId = MadeId + 1;
	const FWorldBuilderStatement Order = MakeStatement(EKind::OrderStop, WorldBuilderFields::JustCreated);
	const FWorldBuilderStatement IsOn = MakeVariableLine(EKind::SwitchVariableIs, AlarmId, 0);
	TestAlwaysThere(*this, TEXT("Created above the order"), {MakeCreate(), Order});
	TestAlwaysThere(*this, TEXT("Created in Then and in Else"), Join(MakeBranch({IsOn}, {MakeCreate()}, {MakeCreate(OtherId)}), {Order}));
	return true;
}

/**
 * "Repeat 3 times: create a tank. Stop the created units." Three rounds always bring units, so the order below the loop is never skipped. The
 * question mark says that it is skipped when they did not come.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26RoundsTest, "RTS.WorldBuilder.Attack26.UnitsCreatedInALoopOfThree",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26RoundsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	constexpr int32 Rounds = 3;
	const FStatements Loop = MakeTimes(Rounds, {MakeCreate()});
	const int32 Made = WorldBuilderFields::GetKeyOfMade(MadeId);
	TestAlwaysThere(*this, TEXT("\"The units just created\" below a loop of three"),
	                Join(Loop, {MakeStatement(EKind::OrderStop, WorldBuilderFields::JustCreated)}));
	TestAlwaysThere(*this, TEXT("\"The created units\" below a loop of three"), Join(Loop, {MakeStatement(EKind::OrderStop, Made)}));
	return true;
}

/**
 * After a test match the player deletes a trigger by mistake, takes that back with undo, and then changes the trigger. Its lines in the log no
 * longer lead to it: the log still takes it for deleted. A trigger that was only changed keeps its lines.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack26LogTest, "RTS.WorldBuilder.Attack26.LogOfATriggerThatUndoBroughtBack",
	WorldBuilderAttack26TriggersPrivate::Flags)

bool FWorldBuilderAttack26LogTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack26TriggersPrivate;
	const FTriggers Played = {MakeAtStart({MakeGift()}), MakeCalled()};
	for (const bool bIsDeletedFirst : {false, true})
	{
		const FMission Mission(Played);
		FTriggers& Triggers = Mission.Document->Mission.Triggers;
		FWorldBuilderTriggerLog Log(Mission.Document, INDEX_NONE);
		(void)Log.Add(EWorldBuilderTriggerLogKind::Ran, 0, 1.f);
		if (bIsDeletedFirst)
		{
			Triggers.RemoveAt(0);
			Log.Follow(Mission.Document->Mission);
			TestNull(TEXT("While the trigger is deleted its line leads nowhere"), Log.FindPresent(Mission.Document->Mission, Log.GetLines()[0]));
			Triggers = Played;
			Log.Follow(Mission.Document->Mission);
			TestNotNull(TEXT("Undo brings the way to the trigger back"), Log.FindPresent(Mission.Document->Mission, Log.GetLines()[0]));
		}
		Triggers[0].Actions.Add(MakeWait(ShortWait));
		Log.Follow(Mission.Document->Mission);
		const FWorldBuilderTrigger* const Found = Log.FindPresent(Mission.Document->Mission, Log.GetLines()[0]);
		TestTrue(FString::Printf(TEXT("The line leads to the changed trigger, %s"),
		                         bIsDeletedFirst ? TEXT("which was deleted and brought back before") : TEXT("which was never deleted")),
		         Found == &Triggers[0]);
	}
	return true;
}

#endif
