// Copyright (C) Bas Blokzijl - All rights reserved.

// The commands and checks of the trigger screen for variables, If/Then/Else and the unit that set a trigger off.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderNumberTexts.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderBranchEditorTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using ERole = EWorldBuilderStatementRole;

	constexpr int32 VariableId = 1;
	constexpr int32 BlockLines = 4;

	/** A map with a region, and everything that the trigger commands need. */
	struct FBench
	{
		TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;

		FBench()
		{
			constexpr double RegionCm = 1000.0;
			constexpr double FarCm = 9000.0;
			Document->Header.Type = EWorldBuilderMapType::Mission;
			FWorldBuilderPoint& Region = Document->Mission.Points.AddDefaulted_GetRef();
			Region.Key = Document->TakeKey();
			Region.Position = FVector2D(FarCm, FarCm);
			Region.Shape = EWorldBuilderRegionShape::Circle;
			Region.HalfSize = FVector2D(RegionCm, RegionCm);
			Editor.Begin(*Document, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
		}

		FWorldBuilderTriggerEditor& GetCommands() { return Editor.GetTriggers(); }
		const TArray<FWorldBuilderStatement>& GetActions() const { return Document->Mission.Triggers[0].Actions; }
		void ChooseAction(const int32 Line) { GetCommands().SelectStatement({ERole::Action, Line}); }

		void Undo()
		{
			History.Undo(*Document, Document->Terrain);
			Editor.CheckSelection();
		}

		/** @return How many errors the check finds, and how many pieces of advice. */
		FIntPoint Judge() const
		{
			FIntPoint Found = FIntPoint::ZeroValue;
			for (const FWorldBuilderTriggerIssue& Each : WorldBuilderTriggerCheck::Find(*Document, Catalog))
			{
				(Each.Issue.bIsError ? Found.X : Found.Y) += 1;
			}
			return Found;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBranchCommandTest, "RTS.WorldBuilder.BranchCommands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBranchCommandTest::RunTest(const FString&)
{
	using namespace WorldBuilderBranchEditorTestsPrivate;
	FBench Bench;
	FWorldBuilderTriggerEditor& Commands = Bench.GetCommands();
	const FWorldBuilderMission Empty = Bench.Document->Mission;
	Commands.AddTrigger();
	const TArray<FWorldBuilderStatement>& Actions = Bench.GetActions();
	TestTrue(TEXT("An If comes with all its marks"), Commands.AddStatement(EKind::IfBlock) && Actions == WorldBuilderBlocks::MakeEmpty());
	TestFalse(TEXT("Nobody adds an Else"), Commands.GetIsAllowed(EKind::ElseBlock));
	Commands.AddStatement(EKind::VariableIs);
	TestTrue(TEXT("Its condition is in it"), Actions[1].Kind == EKind::VariableIs && Commands.GetPlace().Role == ERole::Action);
	const int32 Steps = Bench.History.GetUndoCount();
	TestTrue(TEXT("A variable for the line"), Commands.AddVariableForLine() && Actions[1].VariableId == VariableId);
	TestTrue(TEXT("In one step of undo"), Bench.History.GetUndoCount() == Steps + 1);
	Bench.ChooseAction(2);
	Commands.AddStatement(EKind::WinMatch);
	TestTrue(TEXT("An action goes into Then"), Actions[3].Kind == EKind::WinMatch && WorldBuilderBlocks::GetIsRight(Actions));
	TestFalse(TEXT("Then is not deleted"), (Bench.ChooseAction(2), Commands.DeleteSelected()));
	TestFalse(TEXT("Or turned off"), Commands.ToggleEnabled());
	TestFalse(TEXT("Or copied"), Commands.Copy());

	constexpr int32 AllLines = BlockLines + 2;
	const TArray<FWorldBuilderStatement> Whole = Actions;
	Bench.ChooseAction(0);
	TestTrue(TEXT("The copy goes below the whole If"), Commands.Copy() && Commands.Paste() && Actions.Num() == 2 * AllLines
	         && Commands.GetPlace().Index == AllLines);
	Commands.EditStatement(FText::GetEmpty(), [](FWorldBuilderStatement& If) { If.Needs = EWorldBuilderNeeds::AnyCondition; });
	TArray<int32> Way;
	while (Commands.MoveSelected(-1))
	{
		Way.Add(Commands.GetPlace().Index);
	}
	// Else, below and above the action in Then, and out at the top.
	TestTrue(TEXT("It moves as a whole"), Way == TArray<int32>{5, 4, 3, 0} && Actions[0].Needs == EWorldBuilderNeeds::AnyCondition);
	TestTrue(TEXT("Into the Then of the next one"), Commands.MoveSelected(1) && Commands.GetPlace().Index == 3
	         && WorldBuilderBlocks::GetIsRight(Actions));
	TestTrue(TEXT("It is deleted as a whole"), Commands.DeleteSelected() && Actions == Whole);
	Bench.ChooseAction(0);
	TestTrue(TEXT("Cut and paste"), Commands.Cut() && Actions.IsEmpty() && Commands.Paste() && Actions == Whole);
	TestTrue(TEXT("Turned off"), Commands.ToggleEnabled() && not Actions[0].bIsEnabled && not WorldBuilderBlocks::GetIsLive(Actions, 3));

	int32 Depth = 1;
	for (int32 Then = 2; (Bench.ChooseAction(Then), Commands.AddStatement(EKind::IfBlock)); ++Depth)
	{
		Then = WorldBuilderBlocks::Find(Actions, Commands.GetPlace().Index).Then;
	}
	TestEqual(TEXT("No deeper than the file takes"), Depth, WorldBuilderBlocks::MaxDepth);
	while (Bench.History.GetCanUndo())
	{
		Bench.Undo();
	}
	TestTrue(TEXT("Everything can be undone"), Bench.Document->Mission == Empty);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderVariableCommandTest, "RTS.WorldBuilder.VariableCommands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderVariableCommandTest::RunTest(const FString&)
{
	using namespace WorldBuilderBranchEditorTestsPrivate;
	FBench Bench;
	FWorldBuilderTriggerEditor& Commands = Bench.GetCommands();
	const TArray<FWorldBuilderVariable>& Variables = Bench.Document->Mission.Variables;
	TestTrue(TEXT("Two of them"), Commands.AddVariable() && Commands.AddVariable() && Variables.Num() == 2);
	TestTrue(TEXT("The new one is chosen"), Commands.GetFocus() == EWorldBuilderTriggerFocus::Variable && Commands.GetVariable()->Id == 2);
	Commands.Rename(Variables[0].Name, true);
	TestFalse(TEXT("No two names are the same"), Variables[0].Name == Variables[1].Name);
	Commands.Rename(TEXT("Bunkers"), true);
	Commands.SetVariableStart(MAX_int32, true);
	TestEqual(TEXT("The start value has a limit"), Variables[1].Start, WorldBuilderVariableLimits::MaxValue);
	TestTrue(TEXT("One place up"), Commands.MoveSelected(-1) && Variables[0].Name == TEXT("Bunkers") && not Commands.MoveSelected(-1));

	constexpr int32 Bunkers = 2;
	Commands.AddTrigger();
	Commands.AddStatement(EKind::ShowMessage);
	Commands.EditStatement(FText::GetEmpty(), [](FWorldBuilderStatement& Message)
	{
		Message.Text = TEXT("Left: ") + WorldBuilderVariableTexts::MakeMark(Bunkers);
	});
	Commands.AddStatement(EKind::ChangeVariable);
	Commands.EditStatement(FText::GetEmpty(), [](FWorldBuilderStatement& Change) { Change.VariableId = Bunkers; });
	const FWorldBuilderMission Before = Bench.Document->Mission;
	TestTrue(TEXT("The trigger uses it"), WorldBuilderVariables::GetIsUsedBy(Before.Triggers[0], Bunkers)
	         && not WorldBuilderVariables::GetIsUsedBy(Before.Triggers[0], VariableId));
	Commands.SelectVariable(Bunkers);
	Commands.DeleteSelected();
	const TArray<FWorldBuilderStatement>& Actions = Bench.GetActions();
	TestTrue(TEXT("Nothing names it any more"), Variables.Num() == 1 && Actions[0].Text == TEXT("Left: ") && Actions[1].VariableId == INDEX_NONE);
	Bench.Undo();
	TestTrue(TEXT("Undo brings it back"), Bench.Document->Mission == Before);
	while (Commands.AddVariable())
	{
	}
	TestEqual(TEXT("There is a limit"), Variables.Num(), WorldBuilderVariableLimits::MaxVariables);

	using WorldBuilderNumberTexts::ParseSigned;
	TestEqual(TEXT("Below zero"), ParseSigned(TEXT(" -5 ")).Get(0), -5);
	TestEqual(TEXT("Above it"), ParseSigned(TEXT("12")).Get(0), 12);
	for (const TCHAR* const Bad : {TEXT(""), TEXT("-"), TEXT("--5"), TEXT("5-"), TEXT("a")})
	{
		TestFalse(FString::Printf(TEXT("No number: \"%s\""), Bad), ParseSigned(Bad).IsSet());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBranchCheckTest, "RTS.WorldBuilder.BranchCheck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBranchCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderBranchEditorTestsPrivate;
	FBench Bench;
	FWorldBuilderMission& Mission = Bench.Document->Mission;
	Mission.Variables = {{VariableId, TEXT("Count"), EWorldBuilderVariableType::Number, 0}};
	const FWorldBuilderStatement Start = MakeStatement(EKind::MatchStarts);
	const FWorldBuilderStatement Enter = MakeStatement(EKind::UnitsEnter, Mission.Points[0].Key);
	const FWorldBuilderStatement Words = MakeMessage(TEXT("Test"));
	const FWorldBuilderStatement Ask = MakeVariableLine(EKind::VariableIs, VariableId, 1);
	const FWorldBuilderStatement Add = MakeVariableLine(EKind::ChangeVariable, VariableId, 1);
	const FWorldBuilderStatement Destroy = MakeStatement(EKind::DestroyTarget, WorldBuilderFields::Cause);
	const auto Look = [&Bench, &Mission](const TArray<FWorldBuilderTrigger>& Triggers)
	{
		Mission.Triggers = Triggers;
		return Bench.Judge();
	};
	const FIntPoint Fine(0, 0);
	const FIntPoint OneError(1, 0);
	const FIntPoint OneAdvice(0, 1);
	TestEqual(TEXT("A good If"), Look({MakeTrigger(1, {Start}, MakeBranch({Ask}, {Words}, {Add}))}), Fine);
	TestEqual(TEXT("Nothing to ask"), Look({MakeTrigger(1, {Start}, MakeBranch({}, {Words}))}), OneAdvice);
	FStatements Missing = MakeBranch({MakeVariableLine(EKind::VariableIs, INDEX_NONE, 1)}, {Words});
	TestEqual(TEXT("An empty value inside an If"), Look({MakeTrigger(1, {Start}, Missing)}), OneError);
	Missing[0].bIsEnabled = false;
	Missing.Add(Words);
	TestEqual(TEXT("No problem while the If is off"), Look({MakeTrigger(1, {Start}, Missing)}), Fine);

	TestEqual(TEXT("The unit that came in"), Look({MakeTrigger(1, {Enter}, {Destroy})}), Fine);
	TestEqual(TEXT("The start of the match is no unit"), Look({MakeTrigger(1, {Start}, {Destroy})}), OneError);
	TestEqual(TEXT("Also inside an If"), Look({MakeTrigger(1, {Start}, MakeBranch({Ask}, {Destroy}, {Add}))}), OneError);
	// The question mark beside the action says it, so it is no problem of the map.
	TestEqual(TEXT("Only one of two events has a unit"), Look({MakeTrigger(1, {Enter, Start}, {Destroy})}), Fine);

	const FWorldBuilderTrigger Counter = MakeTrigger(2, {Start}, {Add});
	const FWorldBuilderTrigger Waiting = MakeTrigger(1, {MakeVariableLine(EKind::VariableReaches, VariableId, 1)}, {Words});
	TestEqual(TEXT("The number that is counted"), Look({Waiting, Counter}), Fine);
	TestEqual(TEXT("Nobody counts"), Look({Waiting}), OneAdvice);
	const FWorldBuilderTrigger Early = MakeTrigger(1, {MakeVariableLine(EKind::VariableReaches, VariableId, 0)}, {Words});
	TestEqual(TEXT("It is there from the start"), Look({Early, Counter}), OneAdvice);

	const auto GetOffersCause = [&Bench](const FWorldBuilderTrigger& Trigger, const EKind Kind, const EWorldBuilderField Field)
	{
		const EWorldBuilderStatementRole Role = WorldBuilderStatements::Get(Kind).Role;
		const FWorldBuilderStatementPlace Place{Role, 0};
		return WorldBuilderTriggerChoices::ListOfMatch(*Bench.Document, Trigger, Place, Kind, Field).ContainsByPredicate(
			[](const FWorldBuilderTriggerChoice& Choice) { return Choice.Key == WorldBuilderFields::Cause; });
	};
	const FWorldBuilderTrigger Entered = MakeTrigger(1, {Enter}, {});
	TestTrue(TEXT("The list offers the unit"), GetOffersCause(Entered, EKind::DestroyTarget, EWorldBuilderField::Target));
	TestFalse(TEXT("Not without such an event"), GetOffersCause(Counter, EKind::DestroyTarget, EWorldBuilderField::Target));
	TestFalse(TEXT("Not to an event"), GetOffersCause(Entered, EKind::TargetDestroyed, EWorldBuilderField::Target));
	return true;
}

#endif
