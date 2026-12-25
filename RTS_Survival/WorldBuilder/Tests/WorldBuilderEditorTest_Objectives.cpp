// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for objectives: one that a trigger decides, and their texts.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"

namespace WorldBuilderEditorObjectiveStepsPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EPart = EWorldBuilderTriggerPart;
	using ERole = EWorldBuilderStatementRole;

	/** @return Whether the trigger check has an error about this trigger. */
	bool GetIsBroken(const UWorldBuilderEditor& Editor, const int32 TriggerId)
	{
		return WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()).ContainsByPredicate(
			[TriggerId](const FWorldBuilderTriggerIssue& Found) { return Found.TriggerId == TriggerId && Found.Issue.bIsError; });
	}
}

void UWorldBuilderEditorTestSubsystem::AddObjectiveTriggerSteps()
{
	using namespace WorldBuilderEditorObjectiveStepsPrivate;
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("15e10_objective_trigger"), [this] { StepObjectiveTrigger(); }, bPicture});
	M_Steps.Add({TEXT("15e11_objective_trigger_picker"), [this]
	{
		M_Editor->GetMission().GetTriggers().SelectStatement({ERole::Condition, INDEX_NONE, EPart::Complete});
		M_Widget->GetTriggerScreen()->OpenStatementPicker(ERole::Condition);
	}, bPicture});
	M_Steps.Add({TEXT("15e12_objective_texts"), [this] { StepObjectiveTexts(); }, bPicture});
	M_Steps.Add({TEXT("15e13_objective_by_trigger"), [this]
	{
		M_Editor->GetMission().SelectObjective(M_Editor->GetDocument()->Mission.Objectives.Num() - 1);
	}, bPicture});
	M_Steps.Add({TEXT("15e14_objective_without_trigger"), [this] { StepObjectiveWithoutTrigger(); }, bPicture});
	M_Steps.Add({TEXT("15e15_objective_new_trigger"), [this] { M_Widget->ScrollPanel(1.f); }, bPicture});
	M_Steps.Add({TEXT("objective_without_trigger_off"), [this]
	{
		M_Widget->ScrollPanel(0.f);
		M_Editor->GetMission().RemoveObjective(M_Editor->GetDocument()->Mission.Objectives.Num() - 1);
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepObjectiveTrigger()
{
	using namespace WorldBuilderEditorObjectiveStepsPrivate;
	FWorldBuilderMissionEditor& Editor = M_Editor->GetMission();
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const int32 Survive = Mission.Objectives.IndexOfByPredicate([](const FWorldBuilderObjective& Each)
	{
		return Each.Kind == EWorldBuilderObjectiveKind::Survive;
	});
	Editor.AddObjective();
	Editor.SetObjectiveKind(EWorldBuilderObjectiveKind::ByTrigger);
	const int32 Objective = Mission.Objectives.Num() - 1;
	Check(Commands.AddObjectiveTrigger(Objective), TEXT("new_trigger_for_an_objective"));
	const int32 Id = Commands.GetSelectedTrigger();
	Check(GetIsBroken(*M_Editor, Id), TEXT("objective_trigger_without_a_condition_is_a_problem"));
	const auto SetText = [](const TCHAR* const Words)
	{
		return [Words](FWorldBuilderStatement& Action) { Action.Text = Words; };
	};
	Commands.SelectStatement({ERole::Action, 0, EPart::Main});
	Commands.EditStatement(FText::GetEmpty(), SetText(TEXT("Wait for the relief")));
	Commands.SelectStatement({ERole::Action, 1, EPart::Main});
	Commands.EditStatement(FText::GetEmpty(), SetText(TEXT("They are on their way. Do not leave before they arrive.")));
	Commands.SelectStatement({ERole::Condition, INDEX_NONE, EPart::Complete});
	Commands.AddStatement(EKind::ObjectiveIsDone);
	Commands.EditStatement(FText::GetEmpty(), [Survive](FWorldBuilderStatement& Condition) { Condition.Objective = Survive; });
	Check(not GetIsBroken(*M_Editor, Id), TEXT("objective_trigger_can_play"));
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	Commands.ReturnToScreen();
}

void UWorldBuilderEditorTestSubsystem::StepObjectiveWithoutTrigger()
{
	FWorldBuilderMissionEditor& Editor = M_Editor->GetMission();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	Editor.AddObjective();
	Editor.SetObjectiveKind(EWorldBuilderObjectiveKind::ByTrigger);
	Check(WorldBuilderObjectiveTriggers::GetLacksTrigger(Mission, Mission.Objectives.Num() - 1), TEXT("objective_asks_for_a_trigger"));
}

void UWorldBuilderEditorTestSubsystem::StepObjectiveTexts()
{
	M_Widget->GetTriggerScreen()->ClosePopup();
	M_Widget->CloseTriggerScreen();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
	M_Editor->ApplySettings();
	FWorldBuilderMissionEditor& Editor = M_Editor->GetMission();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	Editor.SelectObjective(0);
	const bool bCouldBeWon = Mission.GetCanBeWon();
	const FWorldBuilderMission Before = Mission;
	Editor.Edit(FText::GetEmpty(), [](FWorldBuilderMission& Changed)
	{
		for (FWorldBuilderObjective& Each : Changed.Objectives)
		{
			Each.bIsBonus = true;
		}
	});
	Check(bCouldBeWon && not Mission.GetCanBeWon(), TEXT("only_bonus_objectives_cannot_win"));
	M_Editor->Undo();
	Check(Mission == Before, TEXT("undo_bonus"));
	Editor.Edit(FText::GetEmpty(), [](FWorldBuilderMission& Changed)
	{
		Changed.Objectives[0].Description = TEXT("They hold the crossroads.\nLeave nobody behind.");
	});
}

#endif
