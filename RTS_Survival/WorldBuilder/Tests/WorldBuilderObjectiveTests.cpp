// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderUnitLimit.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderOldFiles.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderObjectiveTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EPart = EWorldBuilderTriggerPart;
	using ERole = EWorldBuilderStatementRole;
	using FProgress = FWorldBuilderObjectiveProgress;

	constexpr int32 Seed = 1945;
	constexpr float Step = 2.f;
	// Of the triggers that decide an objective in these tests.
	constexpr int32 Survive = 0;
	constexpr int32 Decided = 1;

	/** A match of which the test decides everything but the objectives. */
	class FTestWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		TArray<int32> Left;
		int32 Units = 0;
		int32 Resource = 0;
		TArray<EKind> Done;
		TArray<FString> Texts;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return Units; }
		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 0; }
		virtual int32 GetObjectiveLeft(const int32 Objective) const override
		{
			return Left.IsValidIndex(Objective) ? Left[Objective] : FProgress::Waiting;
		}
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return Resource; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement.Kind);
			Texts.Add(Statement.Text);
			SetLeft(Statement, EKind::StartObjective, 1);
			SetLeft(Statement, EKind::CompleteObjective, FProgress::Done);
			SetLeft(Statement, EKind::FailObjective, FProgress::Lost);
			return INDEX_NONE;
		}

	private:
		void SetLeft(const FWorldBuilderStatement& Statement, const EKind Kind, const int32 Value)
		{
			if (Statement.Kind == Kind && Left.IsValidIndex(Statement.Objective))
			{
				Left[Statement.Objective] = Value;
			}
		}
	};

	FWorldBuilderStatement MakeText(const EKind Kind, const TCHAR* const Words)
	{
		FWorldBuilderStatement Statement = MakeStatement(Kind);
		Statement.Text = Words;
		return Statement;
	}

	/** @return A condition that is true as soon as the player has 500 of a resource. */
	FWorldBuilderStatement MakeRich()
	{
		FWorldBuilderStatement Rich = MakeStatement(EKind::HasResource);
		Rich.Amount = 500;
		return Rich;
	}

	FWorldBuilderStatement MakeAfter(const float Minutes)
	{
		FWorldBuilderStatement After = MakeStatement(EKind::TimeIsAfter);
		After.Minutes = Minutes;
		return After;
	}

	/** @return A trigger that completes its objective when the player is rich and fails it after ten minutes. */
	FWorldBuilderTrigger MakeDecider(const int32 Id, const int32 Objective)
	{
		constexpr float FailMinutes = 10.f;
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, {}, {MakeText(EKind::SetThisTitle, TEXT("Get rich"))});
		Trigger.bIsForObjective = true;
		Trigger.Objective = Objective;
		Trigger.Complete.Conditions = {MakeRich()};
		Trigger.Complete.Actions = {MakeStatement(EKind::CompleteThisObjective), MakeMessage(TEXT("Rich"))};
		Trigger.Fail.Conditions = {MakeAfter(FailMinutes)};
		Trigger.Fail.Actions = {MakeStatement(EKind::FailThisObjective)};
		return Trigger;
	}

	/** @return A mission with an objective to survive, and one that its only trigger decides. */
	TSharedRef<FWorldBuilderDocument> MakeMission()
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Document->Header.Type = EWorldBuilderMapType::Mission;
		FWorldBuilderMission& Mission = Document->Mission;
		FWorldBuilderObjective& First = Mission.Objectives.AddDefaulted_GetRef();
		First.Title = TEXT("Survive");
		First.Description = TEXT("Hold the line.\nHelp is coming.");
		First.Kind = EWorldBuilderObjectiveKind::Survive;
		First.Minutes = 2.f;
		FWorldBuilderObjective& Second = Mission.Objectives.AddDefaulted_GetRef();
		Second.Title = TEXT("Second");
		Second.Kind = EWorldBuilderObjectiveKind::ByTrigger;
		Mission.Triggers = {MakeDecider(1, Decided)};
		return Document;
	}

	UWorldBuilderCatalog& MakeCatalog()
	{
		return *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	}

	/** @return The errors of the trigger check, one on each line. */
	FString ListErrors(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog)
	{
		FString Errors;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(Document, Catalog))
		{
			Errors += Found.Issue.bIsError ? Found.Issue.Text.ToString() + TEXT("\n") : FString();
		}
		return Errors;
	}

	FWorldBuilderObjective MakeObjective(const EWorldBuilderObjectiveKind Kind, const float Minutes = 0.f)
	{
		FWorldBuilderObjective Objective;
		Objective.Kind = Kind;
		Objective.Minutes = Minutes;
		return Objective;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectiveFileTest, "RTS.WorldBuilder.ObjectiveFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectiveFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderObjectiveTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
	FWorldBuilderMission& Mission = Document->Mission;
	Mission.Objectives[Decided].bIsBonus = true;
	Mission.MatchRules.bHasUnitLimit = false;
	Mission.Triggers[0].Complete.bNeedsAllConditions = false;
	Mission.Triggers.Add(MakeTrigger(2, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(TEXT("Ordinary"))}));
	const TArray<uint8> File = Document->ToBytes();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(File, Error);
	if (TestTrue(TEXT("The map is read again: ") + Error.ToString(), Loaded.IsValid()))
	{
		TestTrue(TEXT("The objectives are the same"), Loaded->Mission.Objectives == Mission.Objectives);
		TestTrue(TEXT("The triggers are the same"), Loaded->Mission.Triggers == Mission.Triggers);
		TestFalse(TEXT("The limit stays off"), Loaded->Mission.MatchRules.bHasUnitLimit);
	}
	constexpr uint8 ObjectiveDetails = 18;
	constexpr uint8 MatchRules = 19;
	const TSharedPtr<FWorldBuilderDocument> Old =
		FWorldBuilderDocument::FromBytes(FWorldBuilderOldFile::Make(File, {ObjectiveDetails, MatchRules}), Error);
	if (TestTrue(TEXT("A map without the new parts is read: ") + Error.ToString(), Old.IsValid()))
	{
		const FWorldBuilderMission& Read = Old->Mission;
		TestTrue(TEXT("The title stays, without a description or bonus mark"), Read.Objectives[Survive].Title == TEXT("Survive")
		         && Read.Objectives[Survive].Description.IsEmpty() && not Read.Objectives[Decided].bIsBonus);
		TestTrue(TEXT("The limit is on"), Read.MatchRules.bHasUnitLimit);
		TestTrue(TEXT("The ordinary trigger is untouched"), Read.Triggers.Num() == 2 && Read.Triggers[1] == Mission.Triggers[1]);
	}
	// Somebody else can write what the builder never would: two triggers for one objective, and lines in the wrong place.
	FWorldBuilderTrigger Second = MakeDecider(3, Decided);
	Second.Complete.Actions.Add(MakeStatement(EKind::FailThisObjective));
	Second.Conditions = {MakeRich()};
	Mission.Triggers.Add(Second);
	Mission.Triggers[1].Actions.Add(MakeStatement(EKind::CompleteThisObjective));
	const TSharedPtr<FWorldBuilderDocument> Odd = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (TestTrue(TEXT("An odd map is read: ") + Error.ToString(), Odd.IsValid()))
	{
		const TArray<FWorldBuilderTrigger>& Read = Odd->Mission.Triggers;
		TestTrue(TEXT("One trigger for one objective"), Read[0].Objective == Decided && Read[2].Objective == INDEX_NONE);
		TestTrue(TEXT("Lines in the wrong place are gone"), Read[2].Complete.Actions.Num() == 2 && Read[2].Conditions.IsEmpty()
		         && Read[1].Actions.Num() == 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectiveTriggerCheckTest, "RTS.WorldBuilder.ObjectiveTriggerCheck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectiveTriggerCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderObjectiveTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
	const auto Judge = [&](const TFunctionRef<void(FWorldBuilderTrigger&)> Change)
	{
		Document->Mission.Triggers = {MakeDecider(1, Decided)};
		Change(Document->Mission.Triggers[0]);
		return ListErrors(*Document, Catalog);
	};
	const auto TestProblem = [&](const TCHAR* const What, const TCHAR* const Part, const TFunctionRef<void(FWorldBuilderTrigger&)> Change)
	{
		const FString Errors = Judge(Change);
		TestTrue(FString::Printf(TEXT("%s: %s"), What, *Errors), Errors.Contains(Part));
	};
	const FString Fine = Judge([](FWorldBuilderTrigger&) {});
	TestTrue(TEXT("A good one: ") + Fine, Fine.IsEmpty());
	const FString NoFail = Judge([](FWorldBuilderTrigger& Trigger) { Trigger.Fail = FWorldBuilderTriggerBranch(); });
	TestTrue(TEXT("It need not be able to fail: ") + NoFail, NoFail.IsEmpty());
	TestProblem(TEXT("No objective"), TEXT("no objective"), [](FWorldBuilderTrigger& Trigger) { Trigger.Objective = INDEX_NONE; });
	TestProblem(TEXT("No title"), TEXT("On Objective Start:"), [](FWorldBuilderTrigger& Trigger) { Trigger.Actions.Reset(); });
	TestProblem(TEXT("An empty title"), TEXT("On Objective Start:"), [](FWorldBuilderTrigger& Trigger) { Trigger.Actions[0].Text.Reset(); });
	TestProblem(TEXT("Nothing to complete it"), TEXT("Complete Objective: There is no condition"),
	            [](FWorldBuilderTrigger& Trigger) { Trigger.Complete.Conditions.Reset(); });
	TestProblem(TEXT("A condition that is off"), TEXT("Complete Objective: There is no condition"),
	            [](FWorldBuilderTrigger& Trigger) { Trigger.Complete.Conditions[0].bIsEnabled = false; });
	TestProblem(TEXT("It never completes"), TEXT("Complete Objective: The action"),
	            [](FWorldBuilderTrigger& Trigger) { Trigger.Complete.Actions.RemoveAt(0); });
	TestProblem(TEXT("It fails without a condition"), TEXT("Fail Objective: There is no condition"),
	            [](FWorldBuilderTrigger& Trigger)
	            {
		            Trigger.Fail.Conditions.Reset();
		            Trigger.Fail.Actions.Add(MakeMessage(TEXT("Oh")));
	            });
	const FString OnlyAction = Judge([](FWorldBuilderTrigger& Trigger) { Trigger.Fail.Conditions.Reset(); });
	TestTrue(TEXT("The action that every new trigger has does not have to happen: ") + OnlyAction, OnlyAction.IsEmpty());
	TestProblem(TEXT("It never fails"), TEXT("Fail Objective: The action"),
	            [](FWorldBuilderTrigger& Trigger) { Trigger.Fail.Actions = {MakeMessage(TEXT("Oh"))}; });
	TestProblem(TEXT("It waits for itself"), TEXT("never be true"), [](FWorldBuilderTrigger& Trigger)
	{
		Trigger.Complete.Conditions = {MakeStatement(EKind::ObjectiveIsDone, Decided)};
	});
	TestProblem(TEXT("It starts after itself"), TEXT("never start"), [](FWorldBuilderTrigger& Trigger)
	{
		Trigger.Conditions = {MakeStatement(EKind::ObjectiveIsDone, Decided)};
	});
	Document->Mission.Triggers = {MakeDecider(1, Decided), MakeTrigger(2, {MakeStatement(EKind::MatchStarts)},
	                                                                   {MakeStatement(EKind::RunTrigger, 1)})};
	TestTrue(TEXT("Nobody can run it"), ListErrors(*Document, Catalog).Contains(TEXT("cannot be run")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectiveRunnerTest, "RTS.WorldBuilder.ObjectiveTriggerRuns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectiveRunnerTest::RunTest(const FString&)
{
	using namespace WorldBuilderObjectiveTestsPrivate;
	const auto MakeWorld = []
	{
		FTestWorld World;
		World.Left = {1, FProgress::Waiting};
		return World;
	};
	FTestWorld Rich = MakeWorld();
	FWorldBuilderTriggerRunner Completes({MakeDecider(1, Decided)}, Rich, Seed);
	Completes.Advance(0.f);
	const TArray<EKind> AtStart = {EKind::StartObjective, EKind::SetObjectiveTitle};
	TestTrue(TEXT("It starts at once and sets its title"), Rich.Left[Decided] == 1 && Rich.Done == AtStart && Rich.Texts.Last() == TEXT("Get rich"));
	Completes.Advance(Step);
	TestEqual(TEXT("It stays open"), Rich.Left[Decided], 1);
	Rich.Resource = 500;
	Completes.Advance(Step);
	TestTrue(TEXT("It is completed"), Rich.Left[Decided] == FProgress::Done && Rich.Done.Last() == EKind::ShowMessage);
	const int32 ActionsDone = Rich.Done.Num();
	constexpr float LongSeconds = 1200.f;
	Completes.Advance(LongSeconds);
	TestTrue(TEXT("After that it cannot fail, and nothing runs twice"), Rich.Left[Decided] == FProgress::Done && Rich.Done.Num() == ActionsDone);

	FTestWorld Poor = MakeWorld();
	FWorldBuilderTriggerRunner Fails({MakeDecider(1, Decided)}, Poor, Seed);
	Fails.Advance(0.f);
	Fails.Advance(LongSeconds);
	TestEqual(TEXT("It fails when its time is over"), Poor.Left[Decided], FProgress::Lost);

	FTestWorld Later = MakeWorld();
	Later.Resource = 500;
	FWorldBuilderTrigger Second = MakeDecider(1, Decided);
	Second.Conditions = {MakeStatement(EKind::ObjectiveIsDone, Survive)};
	FWorldBuilderTriggerRunner Follows({Second}, Later, Seed);
	Follows.Advance(Step);
	TestEqual(TEXT("It waits for another objective"), Later.Left[Decided], FProgress::Waiting);
	Later.Left[Survive] = FProgress::Done;
	Follows.Advance(Step);
	TestEqual(TEXT("The players see it before it can end"), Later.Left[Decided], 1);
	Follows.Advance(Step);
	TestEqual(TEXT("Then it ends"), Later.Left[Decided], FProgress::Done);

	// A map with errors can be played, so an unfinished trigger must not decide anything.
	FTestWorld Unfinished = MakeWorld();
	Unfinished.Resource = 500;
	FWorldBuilderTrigger Bare = MakeDecider(1, Decided);
	Bare.Complete.Conditions.Reset();
	Bare.Fail.Conditions.Reset();
	FWorldBuilderTrigger Lost = MakeDecider(2, INDEX_NONE);
	FWorldBuilderTriggerRunner Stays({Bare, Lost}, Unfinished, Seed);
	Stays.Advance(0.f);
	Stays.Advance(LongSeconds);
	TestEqual(TEXT("Without conditions it stays open"), Unfinished.Left[Decided], 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectiveOutcomeTest, "RTS.WorldBuilder.ObjectiveOutcome",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectiveOutcomeTest::RunTest(const FString&)
{
	using namespace WorldBuilderObjectiveTestsPrivate;
	using EObjective = EWorldBuilderObjectiveKind;
	FWorldBuilderObjective Bonus = MakeObjective(EObjective::Destroy);
	Bonus.bIsBonus = true;
	const TArray<FWorldBuilderObjective> Both = {MakeObjective(EObjective::Survive, 2.f), Bonus};
	const auto GetOutcome = [&Both](const int32 Needed, const int32 Extra) { return WorldBuilderObjectives::GetOutcome(Both, {Needed, Extra}); };
	TestTrue(TEXT("A bonus that fails does not lose"), GetOutcome(1, FProgress::Lost) == EWorldBuilderOutcome::Open);
	TestTrue(TEXT("A bonus that is done does not win"), GetOutcome(1, FProgress::Done) == EWorldBuilderOutcome::Open);
	TestTrue(TEXT("An open bonus does not hold back the win"), GetOutcome(FProgress::Done, 1) == EWorldBuilderOutcome::Won);
	TestTrue(TEXT("A lost bonus neither"), GetOutcome(FProgress::Done, FProgress::Lost) == EWorldBuilderOutcome::Won);
	TestTrue(TEXT("The other one still loses"), GetOutcome(FProgress::Lost, FProgress::Done) == EWorldBuilderOutcome::Lost);
	FWorldBuilderMission Mission;
	Mission.Objectives = {Bonus};
	TestFalse(TEXT("Only a bonus cannot win"), Mission.GetCanBeWon());

	/** Plays an objective for a while. @return What is left of it. */
	const auto Play = [](const FWorldBuilderObjective& Objective, const TArray<FWorldBuilderObjectiveSight>& Sights)
	{
		constexpr float LongSeconds = 3600.f;
		FProgress Progress;
		for (const FWorldBuilderObjectiveSight& Sight : Sights)
		{
			Progress.Advance(Objective, Sight, LongSeconds);
		}
		return Progress.Left;
	};
	const FWorldBuilderObjectiveSight Nothing;
	FWorldBuilderObjectiveSight Standing;
	Standing.Targets = 2;
	FWorldBuilderObjectiveSight Fallen;
	Fallen.LostTargets = 2;
	const FWorldBuilderObjective Destroy = MakeObjective(EObjective::Destroy);
	TestTrue(TEXT("Nothing to destroy stays open"), Play(Destroy, {Nothing, Nothing}) > FProgress::Done);
	TestEqual(TEXT("What was destroyed counts"), Play(Destroy, {Standing, Fallen}), FProgress::Done);
	TestTrue(TEXT("Nothing to protect stays open"), Play(MakeObjective(EObjective::Protect, 2.f), {Nothing, Nothing}) > FProgress::Done);
	TestEqual(TEXT("What was protected counts"), Play(MakeObjective(EObjective::Protect, 2.f), {Standing, Standing}), FProgress::Done);
	TestTrue(TEXT("No region to reach stays open"), Play(MakeObjective(EObjective::Reach), {Nothing}) > FProgress::Done);
	TestTrue(TEXT("No region to hold stays open"), Play(MakeObjective(EObjective::Hold, 2.f), {Nothing}) > FProgress::Done);
	TestTrue(TEXT("Only its trigger ends the other kind"), Play(MakeObjective(EObjective::ByTrigger), {Standing, Fallen}) > FProgress::Done);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderUnitLimitTest, "RTS.WorldBuilder.UnitLimit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderUnitLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderUnitLimit;
	FWorldBuilderMatchRules Rules;
	TestEqual(TEXT("Room for the rest"), GetRoom(Rules, MaxUnits - 10, 4), 6);
	TestEqual(TEXT("A full side gets nothing"), GetRoom(Rules, MaxUnits, 0), 0);
	TestEqual(TEXT("Nor one with more"), GetRoom(Rules, MaxUnits + 50, 10), 0);
	Rules.bHasUnitLimit = false;
	TestTrue(TEXT("Without the rule there is always room"), GetRoom(Rules, MaxUnits + 50, 10) > MaxUnits);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectiveCommandTest, "RTS.WorldBuilder.ObjectiveCommands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectiveCommandTest::RunTest(const FString&)
{
	using namespace WorldBuilderObjectiveTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
	FWorldBuilderMission& Mission = Document->Mission;
	Mission.Triggers.Reset();
	const FWorldBuilderMission Before = Mission;
	TestTrue(TEXT("It needs a trigger"), WorldBuilderObjectiveTriggers::GetLacksTrigger(Mission, Decided));
	TestFalse(TEXT("Other objectives do not"), WorldBuilderObjectiveTriggers::GetLacksTrigger(Mission, Survive));
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Document, Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	TestFalse(TEXT("Only for objectives that a trigger decides"), Commands.AddObjectiveTrigger(Survive));
	TestTrue(TEXT("A new trigger belongs to its objective"), Commands.AddObjectiveTrigger(Decided)
	         && Commands.GetTrigger()->Objective == Decided && Commands.GetTrigger()->Name == TEXT("Second"));
	TestFalse(TEXT("One is enough"), Commands.AddObjectiveTrigger(Decided));
	TestFalse(TEXT("Now it has one"), WorldBuilderObjectiveTriggers::GetLacksTrigger(Mission, Decided));
	TestTrue(TEXT("It begins with the title and the action that completes"), WorldBuilderObjectiveTriggers::GetTitle(Mission, Decided) == TEXT("Second")
	         && Commands.GetTrigger()->Complete.Actions.Num() == 1 && Commands.GetTrigger()->Fail.Actions.Num() == 1);
	TestFalse(TEXT("It has no events"), Commands.GetCanAdd(ERole::Event) || Commands.AddStatement(EKind::MatchStarts));
	Commands.SelectStatement({ERole::Condition, INDEX_NONE, EPart::Main});
	TestTrue(TEXT("The start only waits for time or an objective"), Commands.AddStatement(EKind::TimeIsAfter)
	         && Commands.AddStatement(EKind::ObjectiveIsDone) && Commands.GetStatement()->Objective == Survive
	         && not Commands.AddStatement(EKind::HasResource) && not Commands.AddStatement(EKind::CompleteThisObjective));
	Commands.SelectStatement({ERole::Condition, INDEX_NONE, EPart::Complete});
	TestTrue(TEXT("The Complete part takes every condition"), Commands.AddStatement(EKind::HasResource)
	         && Commands.GetPlace() == FWorldBuilderStatementPlace{ERole::Condition, 0, EPart::Complete}
	         && not Commands.AddStatement(EKind::FailThisObjective));
	Commands.Copy();
	Commands.SelectStatement({ERole::Condition, INDEX_NONE, EPart::Fail});
	TestTrue(TEXT("A line can be pasted into another part"), Commands.Paste() && Commands.GetTrigger()->Fail.Conditions.Num() == 1);
	Commands.SelectTrigger(Commands.GetSelectedTrigger());
	Commands.Copy();
	TestTrue(TEXT("A copy belongs to no objective"), Commands.Paste() && Mission.Triggers.Num() == 2 && Mission.Triggers[1].Objective == INDEX_NONE
	         && Mission.Triggers[1].Complete == Mission.Triggers[0].Complete);
	TestTrue(TEXT("Another trigger takes over"), Commands.BindObjective(Mission.Triggers[1].Id, Decided)
	         && Mission.Triggers[0].Objective == INDEX_NONE && Mission.Triggers[1].Objective == Decided);
	Editor.RemoveObjective(Survive);
	TestTrue(TEXT("It follows its objective"), Mission.Triggers[1].Objective == Decided - 1
	         && Mission.Triggers[1].Conditions.Last().Objective == INDEX_NONE);
	Editor.SelectObjective(Decided - 1);
	Editor.SetObjectiveKind(EWorldBuilderObjectiveKind::Survive);
	TestEqual(TEXT("Another kind of objective lets it go"), Mission.Triggers[1].Objective, static_cast<int32>(INDEX_NONE));
	while (History.GetCanUndo())
	{
		History.Undo(*Document, Document->Terrain);
	}
	TestTrue(TEXT("Everything can be undone"), Mission == Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectiveActionTest, "RTS.WorldBuilder.ObjectiveActions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectiveActionTest::RunTest(const FString&)
{
	using namespace WorldBuilderObjectiveTestsPrivate;
	const FWorldBuilderTrigger Trigger = MakeDecider(1, Decided);
	// Both PCs of a co-op match name an action by its number.
	const FWorldBuilderStatement* const Completes = Trigger.FindAction(FWorldBuilderTrigger::GetActionNumber(EPart::Complete, 0));
	const FWorldBuilderStatement* const Fails = Trigger.FindAction(FWorldBuilderTrigger::GetActionNumber(EPart::Fail, 0));
	TestTrue(TEXT("Every part has its own numbers"), Completes && Completes->Kind == EKind::CompleteThisObjective && Fails
	         && Fails->Kind == EKind::FailThisObjective && Trigger.FindAction(0) == &Trigger.Actions[0]);
	TestTrue(TEXT("A number that does not exist"), not Trigger.FindAction(INDEX_NONE) && not Trigger.FindAction(1) && not Trigger.FindAction(MAX_int32));
	const FWorldBuilderStatement Title = WorldBuilderObjectiveTriggers::Resolve(Trigger, Trigger.Actions[0]);
	TestTrue(TEXT("This objective gets its number"), Title.Kind == EKind::SetObjectiveTitle && Title.Objective == Decided
	         && Title.Text == TEXT("Get rich"));
	const FWorldBuilderStatement Words = Trigger.Complete.Actions[1];
	TestTrue(TEXT("Other actions stay as they are"), WorldBuilderObjectiveTriggers::Resolve(Trigger, Words) == Words);
	return true;
}

#endif
