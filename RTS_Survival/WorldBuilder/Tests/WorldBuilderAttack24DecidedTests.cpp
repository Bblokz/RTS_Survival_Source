// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on objectives that triggers decide: each mission is checked and then played by the runner of a match, and judged as the match does.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack24DecidedPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EGame = ERTSGameDifficulty;
	using EObjective = EWorldBuilderObjectiveKind;
	using FProgress = FWorldBuilderObjectiveProgress;
	using FTriggers = TArray<FWorldBuilderTrigger>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 First = 1;
	constexpr int32 Second = 2;
	constexpr int32 Open = 1;
	constexpr float LookSeconds = 0.5f;
	constexpr int32 LooksOfTenMinutes = 1200;

	/** A match in which only triggers do something. */
	class FQuietWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		FQuietWorld(const FWorldBuilderMission& Mission, const EGame Difficulty)
			: M_Difficulty(Difficulty)
		{
			for (int32 Index = 0; Index < Mission.Objectives.Num(); ++Index)
			{
				Left.Add(WorldBuilderTriggers::GetIsObjectiveHeld(Mission, Index) ? FProgress::Waiting : Open);
			}
		}

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 0; }
		virtual int32 GetObjectiveLeft(const int32 Objective) const override
		{
			return Left.IsValidIndex(Objective) ? Left[Objective] : FProgress::Waiting;
		}
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual EGame GetDifficulty() const override { return M_Difficulty; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement.Kind);
			const int32 Now = GetObjectiveLeft(Statement.Objective);
			const bool bIsOver = Now == FProgress::Done || Now == FProgress::Lost;
			if (not Left.IsValidIndex(Statement.Objective) || bIsOver)
			{
				return INDEX_NONE;
			}
			int32& Changed = Left[Statement.Objective];
			Changed = Statement.Kind == EKind::StartObjective && Now == FProgress::Waiting ? Open : Changed;
			Changed = Statement.Kind == EKind::CompleteObjective ? FProgress::Done : Changed;
			Changed = Statement.Kind == EKind::FailObjective ? FProgress::Lost : Changed;
			return INDEX_NONE;
		}

		TArray<EKind> Done;
		TArray<int32> Left;

	private:
		EGame M_Difficulty;
	};

	struct FPlayed
	{
		TArray<EKind> Done;
		TArray<int32> Left;
		EWorldBuilderOutcome Outcome = EWorldBuilderOutcome::Open;
	};

	struct FMission
	{
		explicit FMission(const TArray<EObjective>& Kinds)
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			  , Catalog(NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			Document->Header.Type = EWorldBuilderMapType::Mission;
			for (const EObjective Kind : Kinds)
			{
				FWorldBuilderObjective& Objective = Document->Mission.Objectives.AddDefaulted_GetRef();
				Objective.Kind = Kind;
				Objective.Title = TEXT("Attack 24");
			}
		}

		/** @return Everything that the check says, in one line. */
		FString JoinRemarks() const
		{
			TArray<FString> Remarks;
			for (const FWorldBuilderTriggerIssue& Issue : WorldBuilderTriggerCheck::Find(*Document, *Catalog))
			{
				Remarks.Add(Issue.Issue.Text.ToString());
			}
			return Remarks.IsEmpty() ? FString(TEXT("nothing")) : FString::Join(Remarks, TEXT(" | "));
		}

		/** Plays until the match is decided, as UWorldBuilderMissionSubsystem::JudgeObjectives does: one look, then the outcome, and one last look. */
		FPlayed Play(const EGame Difficulty = EGame::Normal) const
		{
			const FWorldBuilderMission& Mission = Document->Mission;
			FQuietWorld World(Mission, Difficulty);
			FWorldBuilderTriggerRunner Runner(Mission.Triggers, World, Seed, Mission.Variables);
			FPlayed Played;
			for (int32 Look = 0; Look < LooksOfTenMinutes && Played.Outcome == EWorldBuilderOutcome::Open; ++Look)
			{
				Runner.Advance(LookSeconds);
				Played.Outcome = WorldBuilderObjectives::GetOutcome(Mission.Objectives, World.Left);
			}
			// Who listens to the last objective still has a turn.
			constexpr float NoTime = 0.f;
			Runner.Advance(NoTime);
			Played.Done = World.Done;
			Played.Left = World.Left;
			return Played;
		}

		TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderCatalog* Catalog;
	};

	FWorldBuilderStatement MakeTime(const EKind Kind, const float Minutes)
	{
		FWorldBuilderStatement Statement = MakeStatement(Kind);
		Statement.Minutes = Minutes;
		return Statement;
	}

	/** @return A mission with one objective that its own trigger completes after a minute, with these lines before the action that does so. */
	FMission MakeDecided(const FStatements& Before, const TArray<EObjective>& Others = {})
	{
		TArray<EObjective> Kinds = {EObjective::ByTrigger};
		Kinds.Append(Others);
		FMission Mission(Kinds);
		FWorldBuilderTrigger Decider = WorldBuilderObjectiveTriggers::Make(Mission.Document->Mission, 0);
		Decider.Id = First;
		Decider.Complete.Conditions = {MakeTime(EKind::TimeIsAfter, 1.f)};
		Decider.Complete.Actions = Before;
		Decider.Complete.Actions.Add(MakeStatement(EKind::CompleteThisObjective));
		Mission.Document->Mission.Triggers = {Decider};
		return Mission;
	}

	/** Checks that the only way to win a mission never comes, and that the map check says more than about the same map without the fault. */
	void TestNeverWon(FAutomationTestBase& Test, const TCHAR* const What, const FMission& Mission, const FString& Usual, const EGame Difficulty)
	{
		const FPlayed Played = Mission.Play(Difficulty);
		if (not Test.TestEqual(FString::Printf(TEXT("%s: state of the objective after ten minutes"), What), Played.Left[0], Open))
		{
			return;
		}
		const FString Remarks = Mission.JoinRemarks();
		Test.TestTrue(FString::Printf(TEXT("%s: the objective is never completed, so the mission cannot be won. Expected a remark about that; the "
		                                   "check says: %s"), What, *Remarks), Remarks != Usual);
	}
}

/**
 * The Complete part of an objective begins with a loop without end, or with a wait for something that never comes. "Complete Objective" stands
 * below it and is never reached. The docs say that this action must be sure, and the check finds the same fault for "Start an objective".
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24UnreachedTest, "RTS.WorldBuilder.Attack24.CompleteThatIsNeverReached",
	WorldBuilderAttack24DecidedPrivate::Flags)

bool FWorldBuilderAttack24UnreachedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24DecidedPrivate;
	constexpr float RestSeconds = 10.f;
	const TArray<EObjective> Guarded = {EObjective::Protect};
	const FMission Usual = MakeDecided({MakeWait(RestSeconds)}, Guarded);
	TestEqual(TEXT("State of the objective below an ordinary wait"), Usual.Play().Left[0], FProgress::Done);

	const FStatements Endless = MakeBlock(MakeStatement(EKind::RepeatForever), {MakeStatement(EKind::GiveResource), MakeWait(RestSeconds)});
	TestNeverWon(*this, TEXT("Below a loop that never ends"), MakeDecided(Endless, Guarded), Usual.JoinRemarks(), EGame::Normal);

	// What has to be protected without a time is only safe at the end of the match.
	FWorldBuilderStatement Wait = MakeStatement(EKind::WaitUntil);
	Wait.Seconds = 0.f;
	const FStatements Hopeless = MakeBlock(Wait, {}, {MakeStatement(EKind::ObjectiveIsDone, 1)});
	TestNeverWon(*this, TEXT("Below a wait for an objective that is never completed"), MakeDecided(Hopeless, Guarded), Usual.JoinRemarks(),
	             EGame::Normal);
	return true;
}

/**
 * The Complete part has the condition "Difficulty is at least Hard". Whoever plays at Normal can never complete the objective and never win. For an
 * objective that starts only at Hard, and for "Win the match" only at Hard, the check has a remark; here it has none.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24OnlyHardTest, "RTS.WorldBuilder.Attack24.ObjectiveThatIsOnlyCompletedWhenItIsHard",
	WorldBuilderAttack24DecidedPrivate::Flags)

bool FWorldBuilderAttack24OnlyHardTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24DecidedPrivate;
	const FMission Usual = MakeDecided({});
	FWorldBuilderStatement Hard = MakeStatement(EKind::DifficultyIsAtLeast);
	Hard.Difficulty = EGame::Hard;
	FMission OnlyHard = MakeDecided({});
	OnlyHard.Document->Mission.Triggers[0].Complete.Conditions.Add(Hard);
	TestEqual(TEXT("State of the objective at Hard"), OnlyHard.Play(EGame::Hard).Left[0], FProgress::Done);
	TestNeverWon(*this, TEXT("Condition of the Complete part"), OnlyHard, Usual.JoinRemarks(), EGame::Normal);

	FWorldBuilderStatement Wait = MakeStatement(EKind::WaitUntil);
	Wait.Seconds = 0.f;
	TestNeverWon(*this, TEXT("Wait above \"Complete Objective\""), MakeDecided(MakeBlock(Wait, {}, {Hard})), Usual.JoinRemarks(), EGame::Normal);
	return true;
}

/**
 * The player puts "Complete Objective" in a loop. The check refuses that, but says that the action must stand outside of the If. There is no If
 * in the trigger, so the player looks for something that is not there.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24LoopTextTest, "RTS.WorldBuilder.Attack24.CompleteInALoopIsNotInAnIf",
	WorldBuilderAttack24DecidedPrivate::Flags)

bool FWorldBuilderAttack24LoopTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24DecidedPrivate;
	constexpr int32 Rounds = 3;
	FWorldBuilderStatement Loop = MakeStatement(EKind::RepeatTimes);
	Loop.Number = Rounds;
	FMission Mission = MakeDecided({});
	Mission.Document->Mission.Triggers[0].Complete.Actions = MakeBlock(Loop, {MakeStatement(EKind::CompleteThisObjective)});
	const FString Remarks = Mission.JoinRemarks();
	TestTrue(TEXT("The check has something to say about it"), Remarks != MakeDecided({}).JoinRemarks());
	TestFalse(FString::Printf(TEXT("The trigger has a loop and no If. Expected a remark about a loop or a block, the check says: %s"), *Remarks),
	          Remarks.Contains(TEXT("of the If"), ESearchCase::CaseSensitive));
	return true;
}

/**
 * One trigger says "When objective 1 is completed: the end screen says ...", another one completes it, and it is the last objective. When the
 * first stands above the second in the list, the match is over before it looks at the first one again, and the end screen has the words of the game.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24LastObjectiveTest, "RTS.WorldBuilder.Attack24.TriggerOfTheLastObjectiveRunsInAnyOrder",
	WorldBuilderAttack24DecidedPrivate::Flags)

bool FWorldBuilderAttack24LastObjectiveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24DecidedPrivate;
	FWorldBuilderStatement EndText = MakeStatement(EKind::SetEndText);
	EndText.Text = TEXT("The city is saved");
	const auto TestOrder = [this, &EndText](const TCHAR* const What, const EKind Ends, const EKind Event, const bool bListensFirst)
	{
		const FWorldBuilderTrigger Listener = MakeTrigger(First, {MakeStatement(Event, 0)}, {EndText});
		const FWorldBuilderTrigger Decider = MakeTrigger(Second, {MakeTime(EKind::TimePassed, 1.f)}, {MakeStatement(Ends, 0)});
		FMission Mission({EObjective::Reach});
		Mission.Document->Mission.Triggers = bListensFirst ? FTriggers({Listener, Decider}) : FTriggers({Decider, Listener});
		const FPlayed Played = Mission.Play();
		TestTrue(FString(What) + TEXT(": the match is decided"), Played.Outcome != EWorldBuilderOutcome::Open);
		TestTrue(FString::Printf(TEXT("%s, the trigger that waits for it stands %s the other one: expected its text on the end screen, but the "
		                              "match ended before it ran"), What, bListensFirst ? TEXT("above") : TEXT("below")),
		         Played.Done.Contains(EKind::SetEndText));
	};
	for (const bool bListensFirst : {false, true})
	{
		TestOrder(TEXT("The last objective is completed"), EKind::CompleteObjective, EKind::ObjectiveCompleted, bListensFirst);
		TestOrder(TEXT("An objective fails"), EKind::FailObjective, EKind::ObjectiveFailed, bListensFirst);
	}
	return true;
}

/**
 * The only objective protects something without a time, and a trigger completes it ("It counts as done"). A mission is won by that, although
 * GetCanBeWon says no. A co-op match asks GetCanBeWon first and then waits for the enemy base, while the host has stopped judging and all
 * triggers stand still.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24ProtectDoneTest, "RTS.WorldBuilder.Attack24.ProtectThatATriggerCompletes",
	WorldBuilderAttack24DecidedPrivate::Flags)

bool FWorldBuilderAttack24ProtectDoneTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24DecidedPrivate;
	FMission Mission({EObjective::Protect});
	Mission.Document->Mission.Triggers = {
		MakeTrigger(First, {MakeTime(EKind::TimePassed, 1.f)}, {MakeStatement(EKind::CompleteObjective, 0)})
	};
	const FPlayed Played = Mission.Play();
	TestEqual(TEXT("State of the objective after the trigger"), Played.Left[0], FProgress::Done);
	TestTrue(TEXT("A mission is won when its only objective counts as done"), Played.Outcome == EWorldBuilderOutcome::Won);
	const bool bCanBeWon = Mission.Document->Mission.GetCanBeWon();
	TestTrue(FString::Printf(TEXT("The mission of this map is won, so its objectives can win. Expected GetCanBeWon 1, it says %d: the map check "
	                              "calls it impossible to win, and co-op goes on without triggers"), bCanBeWon ? 1 : 0), bCanBeWon);
	return true;
}

/**
 * The Complete part has begun and waits five seconds before "Complete Objective". The condition of the Fail part becomes true meanwhile. The player
 * has done what was asked, so the objective is completed and does not fail.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24WaitsToCompleteTest, "RTS.WorldBuilder.Attack24.FailWhileTheCompletePartWaits",
	WorldBuilderAttack24DecidedPrivate::Flags)

bool FWorldBuilderAttack24WaitsToCompleteTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24DecidedPrivate;
	constexpr float RestSeconds = 5.f;
	// Three seconds after the condition of the other part.
	constexpr float FailMinutes = 1.05f;
	FMission Mission = MakeDecided({MakeMessage(TEXT("Well done")), MakeWait(RestSeconds)});
	Mission.Document->Mission.Triggers[0].Fail.Conditions = {MakeTime(EKind::TimeIsAfter, FailMinutes)};
	const FPlayed Played = Mission.Play();
	TestEqual(TEXT("State of the objective"), Played.Left[0], FProgress::Done);
	TestFalse(TEXT("The Fail part has run"), Played.Done.Contains(EKind::FailObjective));
	TestTrue(TEXT("The mission is won"), Played.Outcome == EWorldBuilderOutcome::Won);
	return true;
}

#endif
