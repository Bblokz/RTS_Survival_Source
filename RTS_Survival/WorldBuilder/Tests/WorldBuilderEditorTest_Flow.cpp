// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for calculated numbers, timers, waits and loops, made with the commands of the
// screen. The play test looks at the variables afterwards.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorFlowStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using FCommands = FWorldBuilderTriggerEditor;

	// Of the first flow trigger: its loop is Actions[0], what the loop adds Actions[1].
	constexpr int32 SumLine = 1;
	constexpr int32 TimesTenLine = 7;

	void AddFlowLine(FCommands& Commands, const EKind Kind, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}

	void AddFlowTrigger(FCommands& Commands, const TCHAR* const Name)
	{
		constexpr bool bIsFinal = true;
		Commands.AddTrigger();
		Commands.Rename(FString::Printf(TEXT("%s: %s"), FlowTestName, Name), bIsFinal);
	}

	int32 AddFlowVariable(FCommands& Commands, const EWorldBuilderVariableType Type, const TCHAR* const Name)
	{
		constexpr bool bIsFinal = true;
		Commands.AddVariable(Type);
		Commands.Rename(Name, bIsFinal);
		return Commands.GetVariable() ? Commands.GetVariable()->Id : INDEX_NONE;
	}

	/** Adds "x number" to a calculated number of the chosen line, as a player does. */
	void AddFixedStep(FCommands& Commands, const EField Field, const EWorldBuilderOperation Operation, const int32 Number)
	{
		Commands.AddStep(Field, EKind::FixedNumber);
		const int32 Step = Commands.GetStep();
		Commands.EditStatement(FText::GetEmpty(), [Number](FWorldBuilderStatement& Source) { Source.Value = Number; });
		Commands.SetOperation(Step, Operation);
		Commands.SelectStep(INDEX_NONE);
	}

	FString ListFlowProblems(const UWorldBuilderEditor& Editor)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const FString Text = Found.Issue.Text.ToString();
			Problems += Text.Contains(FlowTestName) ? Text + TEXT(" ") : FString();
		}
		return Problems;
	}
}

void UWorldBuilderEditorTestSubsystem::AddFlowSteps()
{
	using namespace WorldBuilderEditorFlowStepsPrivate;
	constexpr bool bPicture = true;
	const auto Select = [this](const TCHAR* const Name, const FWorldBuilderStatementPlace& Line)
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		for (const FWorldBuilderTrigger& Trigger : M_Editor->GetDocument()->Mission.Triggers)
		{
			if (Trigger.Name == FString::Printf(TEXT("%s: %s"), FlowTestName, Name))
			{
				Commands.SelectTrigger(Trigger.Id);
				Commands.SelectStatement(Line);
			}
		}
	};
	M_Steps.Add({TEXT("flow_screen"), [this]
	{
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
		M_Editor->ApplySettings();
		M_Editor->GetMission().GetTriggers().ReturnToScreen();
	}, false});
	M_Steps.Add({TEXT("flow_test"), [this] { StepFlowTriggers(); }, false});
	M_Steps.Add({TEXT("12h_loop_and_number"), [Select] { Select(TEXT("scene"), {ERole::Action, SumLine}); }, bPicture});
	M_Steps.Add({TEXT("12h_calculation"), [Select] { Select(TEXT("scene"), {ERole::Action, TimesTenLine}); }, bPicture});
	M_Steps.Add({TEXT("12h_step_of_number"), [this]
	{
		constexpr int32 LastStep = 1;
		M_Editor->GetMission().GetTriggers().SelectStep(LastStep);
	}, bPicture});
	M_Steps.Add({TEXT("12h_sources"), [this]
	{
		M_Widget->GetTriggerScreen()->OpenSourcePicker([](EKind) {});
	}, bPicture});
	M_Steps.Add({TEXT("12h_start_timer"), [Select] { Select(TEXT("timer"), {ERole::Action, 0}); }, bPicture});
	M_Steps.Add({TEXT("12h_flow_actions"), [this]
	{
		M_Widget->GetTriggerScreen()->OpenStatementPicker(ERole::Action);
		M_Widget->GetTriggerScreen()->SearchPicker(TEXT("loop"));
	}, bPicture});
	M_Steps.Add({TEXT("flow_end"), [this]
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		M_Widget->CloseTriggerScreen();
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
		M_Editor->ApplySettings();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepFlowTriggers()
{
	using namespace WorldBuilderEditorFlowStepsPrivate;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const int32 Flow = AddFlowVariable(Commands, EWorldBuilderVariableType::Number, FlowVariable);
	const int32 Units = AddFlowVariable(Commands, EWorldBuilderVariableType::Number, FlowUnits);
	const int32 Matching = AddFlowVariable(Commands, EWorldBuilderVariableType::Number, FlowMatching);
	const int32 Timer = AddFlowVariable(Commands, EWorldBuilderVariableType::Timer, FlowTimer);
	const auto OfVariable = [](const int32 Id, const int32 Value)
	{
		return [Id, Value](FWorldBuilderStatement& Line)
		{
			Line.VariableId = Id;
			Line.Value = Value;
		};
	};

	AddFlowTrigger(Commands, TEXT("scene"));
	AddFlowLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.1f; });
	AddFlowLine(Commands, EKind::RepeatTimes, [](FWorldBuilderStatement& Loop) { Loop.Number = 3; });
	AddFlowLine(Commands, EKind::ChangeVariable, OfVariable(Flow, 0));
	Commands.AddStep(EField::Value, EKind::NumberOfRound);
	AddFlowLine(Commands, EKind::Wait, [](FWorldBuilderStatement& Line) { Line.Seconds = 1.f; });
	// The end of the loop: what comes now goes behind it.
	constexpr int32 EndOfLoop = 3;
	Commands.SelectStatement({ERole::Action, EndOfLoop});
	Commands.AddStatement(EKind::WaitUntil);
	AddFlowLine(Commands, EKind::VariableIs, OfVariable(Flow, 106));
	AddFlowLine(Commands, EKind::SetVariable, OfVariable(Flow, 0));
	Commands.AddStep(EField::Value, EKind::NumberInVariable);
	Commands.EditStatement(FText::GetEmpty(), [Flow](FWorldBuilderStatement& Source) { Source.VariableId = Flow; });
	Commands.SelectStep(INDEX_NONE);
	AddFixedStep(Commands, EField::Value, EWorldBuilderOperation::Times, 10);
	AddFlowLine(Commands, EKind::SetVariable, OfVariable(Matching, 0));
	const auto OnWholeMap = [](FWorldBuilderStatement& Line) { Line.Place.RegionKey = INDEX_NONE; };
	Commands.AddStep(EField::Value, EKind::NumberOfMatching);
	Commands.EditStatement(FText::GetEmpty(), OnWholeMap);
	Commands.SelectStep(INDEX_NONE);
	AddFlowLine(Commands, EKind::RepeatForUnits, OnWholeMap);
	AddFlowLine(Commands, EKind::ChangeVariable, OfVariable(Units, 1));
	TArray<EKind> Kinds;
	for (const FWorldBuilderStatement& Line : Commands.GetTrigger()->Actions)
	{
		Kinds.Add(Line.Kind);
	}
	Check(Kinds == TArray<EKind>({EKind::RepeatTimes, EKind::ChangeVariable, EKind::Wait, EKind::EndBlock, EKind::WaitUntil, EKind::VariableIs,
		EKind::EndBlock, EKind::SetVariable, EKind::SetVariable, EKind::RepeatForUnits, EKind::ChangeVariable, EKind::EndBlock}),
		TEXT("loops_and_waits_are_in_their_places"), FString::FromInt(Kinds.Num()));

	AddFlowTrigger(Commands, TEXT("timer"));
	AddFlowLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; });
	AddFlowLine(Commands, EKind::StartTimer, [Timer](FWorldBuilderStatement& Line)
	{
		Line.VariableId = Timer;
		Line.Seconds = 10.f;
	});
	AddFlowLine(Commands, EKind::ShowTimer, [Timer](FWorldBuilderStatement& Line)
	{
		Line.VariableId = Timer;
		Line.Text = TEXT("Until the blast");
	});
	AddFlowLine(Commands, EKind::AddTimerTime, OfVariable(Timer, 5));

	AddFlowTrigger(Commands, TEXT("at zero"));
	AddFlowLine(Commands, EKind::TimerEnds, [Timer](FWorldBuilderStatement& Event) { Event.VariableId = Timer; });
	AddFlowLine(Commands, EKind::ChangeVariable, OfVariable(Flow, 100));
	const FString Problems = ListFlowProblems(*M_Editor);
	Check(Problems.IsEmpty(), TEXT("flow_test_has_no_problems"), Problems);
}

#endif
