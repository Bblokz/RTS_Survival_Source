// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for variables, If/Then/Else and the unit that set a trigger off. They make a trap for
// an enemy unit, far from everybody; the play test looks whether it closes.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorVariableStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using FCommands = FWorldBuilderTriggerEditor;
	using FChange = TFunctionRef<void(FWorldBuilderStatement&)>;

	const FVector2D TrapPlace(-24000.0, 21000.0);
	// From the end of the list: the triggers of the trap are the last ones.
	constexpr int32 Bait = 4;
	constexpr int32 Trap = 3;
	constexpr int32 Result = 1;

	void AddLine(FCommands& Commands, const EKind Kind, const FChange Change)
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}

	void AddPoints(FCommands& Commands, const int32 Points)
	{
		AddLine(Commands, EKind::ChangeVariable, [Points](FWorldBuilderStatement& Action)
		{
			Action.VariableId = TrapVariable;
			Action.Value = Points;
		});
	}

	/** Chooses the Then or Else of the first If of a trigger, so that new actions go there. */
	void SelectMark(FCommands& Commands, const EKind Mark)
	{
		const TArray<FWorldBuilderStatement>& Actions = Commands.GetTrigger()->Actions;
		const int32 If = Actions.IndexOfByPredicate([](const FWorldBuilderStatement& Each) { return Each.Kind == EKind::IfBlock; });
		const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::Find(Actions, If);
		Commands.SelectStatement({ERole::Action, Mark == EKind::ThenBlock ? Block.Then : Mark == EKind::ElseBlock ? Block.Else : If});
	}

	/** Chooses the first action of a kind; conditions of an If count as actions here. */
	void SelectAction(FCommands& Commands, const EKind Kind)
	{
		const int32 Line = Commands.GetTrigger()->Actions.IndexOfByPredicate([Kind](const FWorldBuilderStatement& Each)
		{
			return Each.Kind == Kind;
		});
		Commands.SelectStatement({ERole::Action, Line});
	}

	/** @return What the check says about the triggers from this place in the list on. */
	FString ListProblems(const UWorldBuilderEditor& Editor, const int32 First)
	{
		const TArray<FWorldBuilderTrigger>& Triggers = Editor.GetDocument()->Mission.Triggers;
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const int32 Index = Triggers.IndexOfByPredicate([&Found](const FWorldBuilderTrigger& Each) { return Each.Id == Found.TriggerId; });
			Problems += Index >= First ? Found.Issue.Text.ToString() + TEXT(" ") : FString();
		}
		return Problems;
	}
}

void UWorldBuilderEditorTestSubsystem::AddVariableSteps()
{
	using namespace WorldBuilderEditorVariableStepsPrivate;
	constexpr bool bPicture = true;
	/** Opens one of the triggers of the trap, counted from the end of the list. */
	const auto Select = [this](const int32 FromEnd) -> FCommands&
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		const TArray<FWorldBuilderTrigger>& Triggers = M_Editor->GetDocument()->Mission.Triggers;
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		Commands.SelectTrigger(Triggers[Triggers.Num() - FromEnd].Id);
		return Commands;
	};
	M_Steps.Add({TEXT("trap_triggers"), [this] { StepTrap(); }, false});
	// In a step of its own: the trigger screen opens after the step that chooses its tool.
	M_Steps.Add({TEXT("trap_result"), [this] { StepTrapResult(); }, false});
	M_Steps.Add({TEXT("12a_if_then_else"), [Select] { SelectMark(Select(Trap), EKind::IfBlock); }, bPicture});
	M_Steps.Add({TEXT("12a_variable"), [this, Select] { Select(Trap).SelectVariable(TrapVariable); }, bPicture});
	M_Steps.Add({TEXT("12a_add_condition"), [this, Select]
	{
		SelectMark(Select(Trap), EKind::IfBlock);
		M_Widget->GetTriggerScreen()->OpenStatementPicker(ERole::Condition);
	}, bPicture});
	M_Steps.Add({TEXT("12a_unit_that_set_it_off"), [this, Select]
	{
		SelectAction(Select(Trap), EKind::DestroyTarget);
		M_Widget->GetTriggerScreen()->OpenValuePicker(EField::Target);
	}, bPicture});
	M_Steps.Add({TEXT("12a_compare"), [Select] { SelectAction(Select(Result), EKind::VariableIs); }, bPicture});
	M_Steps.Add({TEXT("12a_text_with_variable"), [Select] { SelectAction(Select(Result), EKind::ShowMessage); }, bPicture});
	M_Steps.Add({TEXT("12a_insert_variable"), [this] { M_Widget->GetTriggerScreen()->OpenTextVariablePicker(); }, bPicture});
	M_Steps.Add({TEXT("12a_problems"), [this, Select] { StepVariableProblems(Select(Trap)); }, bPicture});
	M_Steps.Add({TEXT("variable_rules"), [this, Select] { StepVariableRules(Select(Trap)); }, false});
}

void UWorldBuilderEditorTestSubsystem::StepTrap()
{
	using namespace WorldBuilderEditorVariableStepsPrivate;
	FWorldBuilderMissionEditor& Editor = M_Editor->GetMission();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	Editor.SetPlacedShape(EWorldBuilderRegionShape::Circle);
	const int32 Region = PlacePoint(TEXT("Trap"), TrapPlace);
	Editor.SetPlacedShape(EWorldBuilderRegionShape::None);
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	FCommands& Commands = Editor.GetTriggers();
	Commands.ReturnToScreen();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const int32 First = Mission.Triggers.Num();
	constexpr bool bIsFinal = true;
	Check(Commands.AddVariable() && Commands.GetVariable()->Id == TrapVariable, TEXT("add_variable"));
	Commands.Rename(TEXT("Trap points"), bIsFinal);
	AddTrapTriggers(Region);
	Check(Mission.Triggers.Num() == First + Bait - Result, TEXT("add_trap_triggers"));
}

void UWorldBuilderEditorTestSubsystem::StepTrapResult()
{
	using namespace WorldBuilderEditorVariableStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const int32 First = Mission.Triggers.Num() + Result - Bait;
	AddTrapResult();
	const FString Problems = ListProblems(*M_Editor, First);
	Check(Mission.Triggers.Num() == First + Bait && Problems.IsEmpty(), TEXT("trap_has_no_problems"), Problems);
}

void UWorldBuilderEditorTestSubsystem::AddTrapTriggers(const int32 Region)
{
	using namespace WorldBuilderEditorVariableStepsPrivate;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	constexpr bool bIsFinal = true;
	const FWorldBuilderGroup* const Enemy = M_Editor->GetDocument()->Mission.Groups.FindByPredicate([](const FWorldBuilderGroup& Group)
	{
		return not Group.GetIsOwn() && Group.GetUnitCount() > 0;
	});
	const FName Unit = Enemy ? Enemy->Units[0].UnitId : NAME_None;
	const auto IsAboutEnemies = [Region](FWorldBuilderStatement& Event)
	{
		Event.PointKey = Region;
		Event.Side = EWorldBuilderTriggerSide::Enemy;
	};
	const auto IsAboutCause = [](const EField Field)
	{
		return [Field](FWorldBuilderStatement& Statement) { Statement.SetKey(Field, WorldBuilderFields::Cause); };
	};
	Commands.AddTrigger();
	Commands.Rename(TEXT("Bait for the trap"), bIsFinal);
	AddLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; });
	AddLine(Commands, EKind::CreateUnits, [&IsAboutEnemies, Unit](FWorldBuilderStatement& Action)
	{
		IsAboutEnemies(Action);
		Action.UnitId = Unit;
		Action.Number = 1;
	});

	Commands.AddTrigger();
	Commands.Rename(TEXT("The trap closes"), bIsFinal);
	AddLine(Commands, EKind::UnitsEnter, IsAboutEnemies);
	AddLine(Commands, EKind::PingPlace, IsAboutCause(EField::Place));
	AddLine(Commands, EKind::Wait, [](FWorldBuilderStatement& Action) { Action.Seconds = 3.f; });
	Commands.AddStatement(EKind::IfBlock);
	AddLine(Commands, EKind::TargetIsAlive, IsAboutCause(EField::Target));
	SelectMark(Commands, EKind::ThenBlock);
	AddLine(Commands, EKind::DestroyTarget, IsAboutCause(EField::Target));
	AddPoints(Commands, TrapPointsForUnit);
	SelectMark(Commands, EKind::ElseBlock);
	AddPoints(Commands, -TrapPoints);

	Commands.AddTrigger();
	Commands.Rename(TEXT("Nobody is left in the trap"), bIsFinal);
	AddLine(Commands, EKind::UnitsLeave, IsAboutEnemies);
	AddLine(Commands, EKind::PingPlace, IsAboutCause(EField::Place));
	AddPoints(Commands, TrapPoints - TrapPointsForUnit);
}

void UWorldBuilderEditorTestSubsystem::AddTrapResult()
{
	using namespace WorldBuilderEditorVariableStepsPrivate;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	constexpr bool bIsFinal = true;
	const auto Compare = [](const EWorldBuilderCompare How)
	{
		return [How](FWorldBuilderStatement& Statement)
		{
			Statement.VariableId = TrapVariable;
			Statement.Value = TrapPoints;
			Statement.Compare = How;
		};
	};
	Commands.AddTrigger();
	Commands.Rename(TEXT("Count the trap"), bIsFinal);
	AddLine(Commands, EKind::VariableReaches, Compare(EWorldBuilderCompare::AtLeast));
	Commands.AddStatement(EKind::IfBlock);
	AddLine(Commands, EKind::VariableIs, Compare(EWorldBuilderCompare::Exactly));
	SelectMark(Commands, EKind::ThenBlock);
	AddLine(Commands, EKind::Wait, [](FWorldBuilderStatement& Action) { Action.Seconds = 1.f; });
	AddLine(Commands, EKind::ShowMessage, [](FWorldBuilderStatement& Action) { Action.Text = TEXT("The trap has closed. Points: "); });
	Screen->OpenTextVariablePicker();
	Screen->MovePicker(1);
	Screen->ConfirmPicker();
	const FWorldBuilderStatement* const Message = Commands.GetStatement();
	Check(Message && WorldBuilderVariableTexts::ListIds(Message->Text) == TArray<int32>{TrapVariable}, TEXT("insert_a_variable_in_a_text"));
	SelectMark(Commands, EKind::ElseBlock);
	Commands.AddStatement(EKind::LoseMatch);
}

void UWorldBuilderEditorTestSubsystem::StepVariableProblems(FWorldBuilderTriggerEditor& Commands)
{
	using namespace WorldBuilderEditorVariableStepsPrivate;
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Mission;
	SelectAction(Commands, EKind::DestroyTarget);
	Commands.EditStatement(FText::GetEmpty(), [](FWorldBuilderStatement& Action) { Action.TargetKey = INDEX_NONE; });
	const FText Cause = WorldBuilderTriggerChoices::Get(*M_Editor->GetDocument(), *M_Editor->GetCatalog(), EField::Target,
	                                                    WorldBuilderFields::Cause, Commands.GetTrigger()).Name;
	Screen->OpenValuePicker(EField::Target);
	Screen->SearchPicker(Cause.ToString());
	Screen->MovePicker(1);
	Screen->ConfirmPicker();
	Check(not Cause.IsEmpty() && Mission == Before, TEXT("choose_the_unit_that_set_it_off"));
	M_Editor->Undo();
	M_Editor->Undo();
	Check(Mission == Before, TEXT("undo_unit_that_set_it_off"));
	const int32 First = Mission.Triggers.Num() - Bait;
	Commands.SelectVariable(TrapVariable);
	Commands.DeleteSelected();
	Commands.SelectTrigger(Mission.Triggers[First + Bait - Trap].Id);
	Check(Mission.Variables.IsEmpty() && not ListProblems(*M_Editor, First).IsEmpty(), TEXT("deleted_variable_is_a_problem"));
}

void UWorldBuilderEditorTestSubsystem::StepVariableRules(FWorldBuilderTriggerEditor& Commands)
{
	using namespace WorldBuilderEditorVariableStepsPrivate;
	M_Editor->Undo();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Mission;
	Check(ListProblems(*M_Editor, Mission.Triggers.Num() - Bait).IsEmpty(), TEXT("undo_delete_variable"));
	const int32 Lines = Commands.GetTrigger()->Actions.Num();
	SelectMark(Commands, EKind::IfBlock);
	const bool bIsPasted = Commands.Copy() && Commands.Paste();
	const TArray<FWorldBuilderStatement>& Actions = Commands.GetTrigger()->Actions;
	Check(bIsPasted && Actions.Num() > Lines && WorldBuilderBlocks::GetIsRight(Actions), TEXT("copy_a_whole_if"));
	M_Editor->Undo();
	SelectMark(Commands, EKind::IfBlock);
	Check(Commands.MoveSelected(-1) && Commands.GetTrigger()->Actions[1].Kind == EKind::IfBlock, TEXT("move_a_whole_if"));
	M_Editor->Undo();
	SelectMark(Commands, EKind::IfBlock);
	Commands.DeleteSelected();
	Check(Commands.GetTrigger()->Actions.Num() == 2, TEXT("delete_a_whole_if"));
	M_Editor->Undo();
	Check(Mission == Before, TEXT("undo_if"));
	M_Widget->CloseTriggerScreen();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
	M_Editor->ApplySettings();
}

#endif
