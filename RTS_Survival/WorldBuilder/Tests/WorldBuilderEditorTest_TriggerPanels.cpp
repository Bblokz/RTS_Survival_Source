// Copyright (C) Bas Blokzijl - All rights reserved.

// Pictures of the trigger screen: its problems, the boxes beside the sliders, whose base, and the kinds of units.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"

namespace WorldBuilderEditorTriggerPanelStepsPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	const TCHAR* const TriggerName = TEXT("Our base is under attack");
}

void UWorldBuilderEditorTestSubsystem::AddTriggerPanelSteps()
{
	using namespace WorldBuilderEditorTriggerPanelStepsPrivate;
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("15e6_trigger_problems"), [this] { StepTriggerProblems(); }, bPicture});
	M_Steps.Add({TEXT("15e7_trigger_whose_base"), [this] { StepTriggerBases(); }, bPicture});
	M_Steps.Add({TEXT("15e8_trigger_time_boxes"), [this]
	{
		constexpr float FiveAndHalf = 330.f;
		FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
		Commands.AddStatement(EKind::Wait);
		Commands.EditStatement(FText::GetEmpty(), [](FWorldBuilderStatement& Action) { Action.Seconds = FiveAndHalf; });
	}, bPicture});
	M_Steps.Add({TEXT("15e9_trigger_unit_filter"), [this] { StepTriggerUnitFilter(); }, bPicture});
	M_Steps.Add({TEXT("trigger_panels_undo"), [this] { StepEndTriggerPanels(); }, false});
}

void UWorldBuilderEditorTestSubsystem::StepTriggerProblems()
{
	using namespace WorldBuilderEditorTriggerPanelStepsPrivate;
	M_Widget->GetTriggerScreen()->ClosePopup();
	M_TriggersBefore = M_Editor->GetDocument()->Mission.Triggers.Num();
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	constexpr bool bIsFinal = true;
	Commands.AddTrigger();
	Commands.Rename(TEXT("An empty one"), bIsFinal);
	Commands.AddTrigger();
	Commands.Rename(TriggerName, bIsFinal);
	Commands.AddStatement(EKind::BaseAttacked);
	Commands.AddStatement(EKind::RevealRegion);
	Commands.EditStatement(FText::GetEmpty(), [](FWorldBuilderStatement& Action) { Action.PointKey = INDEX_NONE; });
	Check(M_Editor->GetDocument()->Mission.Triggers.Num() == M_TriggersBefore + 2, TEXT("triggers_with_problems"));
}

void UWorldBuilderEditorTestSubsystem::StepTriggerBases()
{
	using namespace WorldBuilderEditorTriggerPanelStepsPrivate;
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	Commands.SelectStatement({ERole::Event, 0});
	const FWorldBuilderStatement* const Event = Commands.GetStatement();
	Check(Event && Event->Bases == WorldBuilderFields::EveryPlayer, TEXT("base_of_every_player_at_first"));
	const uint8 Chosen = WorldBuilderFields::GetOwnerBit(EWorldBuilderOwner::Player1)
		| WorldBuilderFields::GetOwnerBit(EWorldBuilderOwner::Enemy);
	Commands.EditStatement(FText::GetEmpty(), [Chosen](FWorldBuilderStatement& Changed) { Changed.Bases = Chosen; });
}

void UWorldBuilderEditorTestSubsystem::StepTriggerUnitFilter()
{
	using namespace WorldBuilderEditorTriggerPanelStepsPrivate;
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	M_Editor->GetMission().GetTriggers().AddStatement(EKind::CreateUnits);
	Screen->OpenValuePicker(EWorldBuilderField::Unit);
	const bool bHasTanks = Screen->GetPicker().Rows.ContainsByPredicate([](const FWorldBuilderPickerRow& Row)
	{
		return Row.OfUnit == EWorldBuilderUnitFilter::Tanks;
	});
	Screen->FilterPicker(EWorldBuilderUnitFilter::Tanks);
	const FWorldBuilderPicker& Picker = Screen->GetPicker();
	Check(bHasTanks && Picker.Rows.IsValidIndex(Picker.Chosen) && Picker.Rows[Picker.Chosen].OfUnit == EWorldBuilderUnitFilter::Tanks,
	      TEXT("unit_filter_shows_tanks"));
}

void UWorldBuilderEditorTestSubsystem::StepEndTriggerPanels()
{
	M_Widget->GetTriggerScreen()->ClosePopup();
	const TArray<FWorldBuilderTrigger>& Triggers = M_Editor->GetDocument()->Mission.Triggers;
	// More than the steps above can have made, so that a mistake cannot take back the whole map.
	constexpr int32 MaxUndo = 20;
	for (int32 Step = 0; Step < MaxUndo && Triggers.Num() > M_TriggersBefore; ++Step)
	{
		M_Editor->Undo();
	}
	Check(Triggers.Num() == M_TriggersBefore, TEXT("undo_triggers_with_problems"));
}

#endif
