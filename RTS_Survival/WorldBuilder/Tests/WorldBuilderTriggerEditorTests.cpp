// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerTemplates.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderTriggerEditorTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	const FName UnitId(TEXT("test_unit"));

	UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderUnitEntry& Unit = Catalog->Units.AddDefaulted_GetRef();
		Unit.Id = UnitId;
		Unit.bIsForPlayer = true;
		return *Catalog;
	}

	int32 AddForce(FWorldBuilderDocument& Document, const EWorldBuilderGroupType Type)
	{
		FWorldBuilderGroup& Force = Document.Mission.Groups.AddDefaulted_GetRef();
		Force.Key = Document.TakeKey();
		Force.Type = Type;
		Force.Units = {{UnitId, 2}};
		return Force.Key;
	}

	/** @return A mission with a region, a wave, guards in this order, and an objective to survive. */
	TSharedRef<FWorldBuilderDocument> MakeMission()
	{
		constexpr double FarCm = 9000.0;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Document->Header.Type = EWorldBuilderMapType::Mission;
		FWorldBuilderMission& Mission = Document->Mission;
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = Document->TakeKey();
		Region.Position = FVector2D(FarCm, FarCm);
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(1000.0, 1000.0);
		AddForce(*Document, EWorldBuilderGroupType::AttackWave);
		AddForce(*Document, EWorldBuilderGroupType::Guard);
		FWorldBuilderObjective& Objective = Mission.Objectives.AddDefaulted_GetRef();
		Objective.Title = TEXT("Survive");
		Objective.Kind = EWorldBuilderObjectiveKind::Survive;
		Objective.Minutes = 2.f;
		return Document;
	}

	/** What the check says about the triggers. */
	struct FVerdict
	{
		int32 Errors = 0;
		int32 Advice = 0;
		FString First;
	};

	FVerdict Judge(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog)
	{
		FVerdict Verdict;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(Document, Catalog))
		{
			(Found.Issue.bIsError ? Verdict.Errors : Verdict.Advice) += 1;
			Verdict.First = Verdict.First.IsEmpty() ? Found.Issue.Text.ToString() : Verdict.First;
		}
		return Verdict;
	}

	const FWorldBuilderStatement Start = FWorldBuilderStatement();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerCheckTest, "RTS.WorldBuilder.TriggerCheck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerEditorTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
	FWorldBuilderMission& Mission = Document->Mission;
	const int32 Wave = Mission.Groups[0].Key;
	const int32 Guard = Mission.Groups[1].Key;
	const FWorldBuilderStatement Words = MakeMessage(TEXT("Test"));
	const auto Look = [&](const TArray<FWorldBuilderTrigger>& Triggers)
	{
		Mission.Triggers = Triggers;
		return Judge(*Document, Catalog);
	};
	const FWorldBuilderTrigger Good = MakeTrigger(1, {Start}, {Words});
	const FVerdict Fine = Look({Good});
	TestTrue(TEXT("A good trigger: ") + Fine.First, Fine.Errors == 0 && Fine.Advice == 0);
	TestEqual(TEXT("No event"), Look({MakeTrigger(1, {}, {Words})}).Errors, 1);
	TestEqual(TEXT("Another one runs it"),
	          Look({MakeTrigger(1, {}, {Words}), MakeTrigger(2, {Start}, {MakeStatement(EKind::RunTrigger, 1)})}).Errors, 0);
	TestEqual(TEXT("No action"), Look({MakeTrigger(1, {Start}, {})}).Errors, 1);
	FWorldBuilderTrigger Lost = MakeTrigger(1, {Start}, {Words, MakeStatement(EKind::RevealRegion)});
	TestEqual(TEXT("No region"), Look({Lost}).Errors, 1);
	Lost.Actions[1].bIsEnabled = false;
	TestEqual(TEXT("A line that is off is no problem"), Look({Lost}).Errors, 0);
	FWorldBuilderTrigger Sleeper = Good;
	Sleeper.bIsInitiallyOn = false;
	TestEqual(TEXT("Nobody turns it on"), Look({Sleeper}).Errors, 1);
	TestEqual(TEXT("Somebody turns it on"), Look({Sleeper, MakeTrigger(2, {Start}, {MakeStatement(EKind::TurnTriggerOn, 1)})}).Errors, 0);
	Sleeper.bIsEnabled = false;
	TestEqual(TEXT("A trigger that is off is no problem"), Look({Sleeper}).Errors, 0);
	TestEqual(TEXT("The wave of a trigger that waits for it"),
	          Look({MakeTrigger(1, {MakeStatement(EKind::ForceArrived, Wave)}, {MakeStatement(EKind::SendForce, Wave)})}).Errors, 2);
	const FWorldBuilderTrigger Fallen = MakeTrigger(1, {MakeStatement(EKind::TargetDestroyed, Guard)}, {MakeStatement(EKind::StartObjective, 0)});
	TestEqual(TEXT("Guards that are always there"), Look({Fallen}).Errors, 0);
	Mission.Groups[1].MinDifficulty = ERTSGameDifficulty::Hard;
	const FVerdict Unsure = Look({Fallen});
	TestTrue(TEXT("Guards that can stay away hold back the objective"), Unsure.Errors == 1 && Unsure.Advice == 1);
	FWorldBuilderTrigger Circle = MakeTrigger(1, {Start}, {MakeStatement(EKind::RunTrigger, 1)});
	TestEqual(TEXT("One that runs once ends its circle"), Look({Circle}).Advice, 0);
	Circle.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	TestEqual(TEXT("One that repeats does not"), Look({Circle}).Advice, 1);
	FWorldBuilderTrigger Called = Good;
	Called.bIsInitiallyOn = false;
	TestEqual(TEXT("One that is off can still be run by another"),
	          Look({Called, MakeTrigger(2, {Start}, {MakeStatement(EKind::RunTrigger, 1)})}).Errors, 0);
	FWorldBuilderStatement Attack = MakeStatement(EKind::OrderAttack, Mission.Points[0].Key);
	Attack.TargetKey = WorldBuilderFields::JustCreated;
	const FWorldBuilderStatement Send = MakeStatement(EKind::SendForce, Wave);
	const FVerdict Ordered = Look({MakeTrigger(1, {Start}, {Send, Attack})});
	TestTrue(TEXT("The units just created attack: ") + Ordered.First, Ordered.Errors == 0 && Ordered.Advice == 0);
	const FVerdict Nobody = Look({MakeTrigger(1, {Start}, {Attack, Send})});
	TestTrue(TEXT("Nothing was created yet"), Nobody.Errors == 0 && Nobody.Advice == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerCommandTest, "RTS.WorldBuilder.TriggerCommands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerCommandTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerEditorTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
	const FWorldBuilderMission& Mission = Document->Mission;
	const FWorldBuilderMission Empty = Mission;
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Document, Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	TestFalse(TEXT("No line without a trigger"), Commands.AddStatement(EKind::ShowMessage));
	Commands.AddFolder();
	Commands.AddTrigger();
	Commands.AddTrigger();
	TestTrue(TEXT("Two triggers in a folder"), Mission.Triggers.Num() == 2 && Mission.Triggers[1].FolderId == Mission.TriggerFolders[0].Id
	         && Commands.GetFocus() == EWorldBuilderTriggerFocus::Trigger && Commands.GetSelectedTrigger() == Mission.Triggers[1].Id);
	Commands.AddStatement(EKind::UnitsEnter);
	TestEqual(TEXT("A new line names the region"), Commands.GetStatement()->PointKey, Mission.Points[0].Key);
	Commands.AddStatement(EKind::RunTrigger);
	TestEqual(TEXT("It does not name its own trigger"), Commands.GetStatement()->TriggerId, Mission.Triggers[0].Id);
	Commands.EditStatement(FText::GetEmpty(), [&Commands](FWorldBuilderStatement& Run) { Run.TriggerId = Commands.GetSelectedTrigger(); });
	Commands.SelectTrigger(Mission.Triggers[1].Id);
	TestTrue(TEXT("Copy and paste"), Commands.Copy() && Commands.Paste() && Mission.Triggers.Num() == 3);
	TestTrue(TEXT("The copy runs itself"), Mission.Triggers[2].Actions[0].TriggerId == Mission.Triggers[2].Id && Mission.Triggers[2].Id == 3);
	const int32 Steps = History.GetUndoCount();
	Commands.Rename(TEXT("Am"), false);
	Commands.Rename(TEXT("Ambush"), true);
	TestTrue(TEXT("A name is one step of undo"), History.GetUndoCount() == Steps + 1 && Mission.Triggers[2].Name == TEXT("Ambush"));
	TestTrue(TEXT("One place up"), Commands.MoveSelected(-1) && Mission.Triggers[1].Id == 3 && not Commands.MoveSelected(-5));
	const FWorldBuilderMission Before = Mission;
	Commands.SelectTrigger(2);
	Commands.EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger) { Trigger.Actions[0].TriggerId = 3; });
	Commands.SelectTrigger(3);
	Commands.DeleteSelected();
	TestEqual(TEXT("What names a deleted trigger is empty"), Mission.Triggers.Last().Actions[0].TriggerId, static_cast<int32>(INDEX_NONE));
	History.Undo(*Document, Document->Terrain);
	History.Undo(*Document, Document->Terrain);
	TestTrue(TEXT("Undo brings all back"), Mission == Before);
	Commands.SelectFolder(Mission.TriggerFolders[0].Id);
	Commands.DeleteSelected();
	TestTrue(TEXT("The triggers of a folder stay"),
	         Mission.TriggerFolders.IsEmpty() && Mission.Triggers.Num() == 3 && Mission.Triggers[0].FolderId == INDEX_NONE);
	while (Document->Mission.Triggers.Num() < WorldBuilderTriggerLimits::MaxTriggers - 1)
	{
		Document->Mission.Triggers.Add(MakeTrigger(Document->Mission.Triggers.Num() + 100, {}, {}));
	}
	TestTrue(TEXT("There is room for one more"), Commands.AddTrigger());
	TestFalse(TEXT("There is a limit"), Commands.AddTrigger());
	while (History.GetCanUndo())
	{
		History.Undo(*Document, Document->Terrain);
	}
	TestTrue(TEXT("Everything can be undone"), Mission == Empty && Commands.GetFocus() == EWorldBuilderTriggerFocus::Nothing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerCopyTest, "RTS.WorldBuilder.TriggerCopies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerCopyTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerEditorTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
	FWorldBuilderMission& Mission = Document->Mission;
	Mission.Objectives.Add_GetRef(FWorldBuilderObjective(Mission.Objectives[0])).Title = TEXT("Second");
	Mission.Objectives.Add_GetRef(FWorldBuilderObjective(Mission.Objectives[0])).Title = TEXT("Third");
	FWorldBuilderStatement Attack = MakeStatement(EKind::OrderAttack, Mission.Points[0].Key);
	Attack.TargetKey = WorldBuilderFields::JustCreated;
	Mission.Triggers = {MakeTrigger(1, {Start}, {MakeStatement(EKind::StartObjective, 2), MakeStatement(EKind::StartObjective, 0), Attack})};
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Document, Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	/** Pastes the copy and tells which objectives it names. */
	const auto PasteCopy = [&Commands]
	{
		Commands.Paste();
		const TArray<FWorldBuilderStatement>& Actions = Commands.GetTrigger()->Actions;
		return FIntPoint(Actions[0].Objective, Actions[1].Objective);
	};
	Commands.SelectTrigger(1);
	Commands.Copy();
	TestTrue(TEXT("The copy names the same"), PasteCopy() == FIntPoint(2, 0));
	Editor.RemoveObjective(1);
	TestTrue(TEXT("It follows its objective when another one goes"), PasteCopy() == FIntPoint(1, 0));
	while (Mission.Objectives.Num() < 3)
	{
		History.Undo(*Document, Document->Terrain);
		Editor.CheckSelection();
	}
	TestTrue(TEXT("And when undo brings that one back"), PasteCopy() == FIntPoint(2, 0));
	Editor.RemoveObjective(0);
	TestTrue(TEXT("An objective that is gone leaves an empty value"), PasteCopy() == FIntPoint(1, INDEX_NONE));
	const TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(*Document, Catalog, EWorldBuilderField::Attackers);
	TestTrue(TEXT("They are the last choice"), Choices.Num() == 3 && Choices.Last().Key == WorldBuilderFields::JustCreated
	         && not Choices.Last().Name.IsEmpty() && not Choices.Last().Place.IsSet());
	// Saving empties keys of things that are gone, and loading gives everything a new key.
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (TestTrue(TEXT("The map is read again: ") + Error.ToString(), Loaded.IsValid()))
	{
		const FWorldBuilderStatement& Read = Loaded->Mission.Triggers[0].Actions[2];
		TestTrue(TEXT("The units just created are still meant"), Read.Kind == EKind::OrderAttack
		         && WorldBuilderFields::GetIsJustCreated(EWorldBuilderField::Attackers, Read.TargetKey));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerTemplateTest, "RTS.WorldBuilder.TriggerTemplates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerTemplateTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerEditorTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderTriggerTemplate::Count); ++Index)
	{
		const EWorldBuilderTriggerTemplate Template = static_cast<EWorldBuilderTriggerTemplate>(Index);
		const FString Name = WorldBuilderTriggerTemplates::GetName(Template).ToString();
		const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
		AddForce(*Document, EWorldBuilderGroupType::Own);
		FWorldBuilderMissionEditor Editor;
		Editor.Begin(*Document, Catalog, [](FWorldBuilderEdit&&) {});
		TestTrue(Name + TEXT(" makes triggers"), Editor.GetTriggers().AddTemplate(Template) && not Document->Mission.Triggers.IsEmpty());
		const FVerdict Verdict = Judge(*Document, Catalog);
		TestTrue(Name + TEXT(" works on a map that has everything: ") + Verdict.First, Verdict.Errors == 0);
	}
	return true;
}

#endif
