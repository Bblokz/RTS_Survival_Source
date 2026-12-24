// Copyright (C) Bas Blokzijl - All rights reserved.

// The layout of a trigger that decides an objective: when the objective starts on top, and below that side by side what
// completes it, what makes it fail, and what happens when it starts.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderObjectiveTriggerCheck.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectiveTriggerScreen"

namespace WorldBuilderObjectiveTriggerScreenPrivate
{
	using EPart = EWorldBuilderTriggerPart;
	using ERole = EWorldBuilderStatementRole;

	constexpr float PartTop = 10.f;
	constexpr float ColumnGap = 12.f;
	constexpr float FixedIndent = 10.f;
}

void UW_WorldBuilderTriggers::AddObjectiveContent(const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderObjectiveTriggerScreenPrivate;
	AddObjectiveLine(Trigger);
	AddSection(*M_Widgets.Content, Trigger, {EPart::Main, ERole::Condition},
	           Trigger.Conditions.IsEmpty() ? LOCTEXT("StartsAtOnce", "Objective starts at once")
	                                        : LOCTEXT("StartsWhen", "Objective starts when"));
	UHorizontalBox* const Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	for (const EPart Part : {EPart::Complete, EPart::Fail, EPart::Main})
	{
		AddPartColumn(*Columns, Trigger, Part);
	}
	Parts().AddSpaced(*M_Widgets.Content, *Columns, PartTop);
}

void UW_WorldBuilderTriggers::AddObjectiveLine(const FWorldBuilderTrigger& Trigger)
{
	const FWorldBuilderMission& Mission = Document().Mission;
	const bool bIsBound = Mission.Objectives.IsValidIndex(Trigger.Objective);
	FWorldBuilderLineLook Look;
	Look.Text = bIsBound
		            ? FText::Format(LOCTEXT("Decides", "Objective {0}: {1}"), Trigger.Objective + 1,
		                            WorldBuilderObjectiveTexts::GetTitle(Mission, Trigger.Objective))
		            : LOCTEXT("ChooseObjective", "Choose an objective");
	Look.Icon = TEXT("Objectives");
	Look.Color = bIsBound ? M_Skin.Bright() : M_Skin.Warning();
	Look.bIsBold = true;
	AddLine(*M_Widgets.Content, Look, [this] { OpenObjectivePicker(); });
	// A right click is for the menu.
	M_Lines.Last().Select = [this] { Triggers().SelectStatement(FWorldBuilderStatementPlace()); };
}

void UW_WorldBuilderTriggers::AddPartColumn(UHorizontalBox& Columns, const FWorldBuilderTrigger& Trigger,
                                            const EWorldBuilderTriggerPart Part)
{
	using namespace WorldBuilderObjectiveTriggerScreenPrivate;
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	UHorizontalBoxSlot* const ColumnSlot = Columns.AddChildToHorizontalBox(Column);
	ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ColumnSlot->SetPadding(FMargin(Columns.GetChildrenCount() > 1 ? ColumnGap : 0.f, 0.f, 0.f, 0.f));
	Parts().AddHeading(*Column, WorldBuilderObjectiveTriggerCheck::GetPartName(Part));
	if (Part != EPart::Main)
	{
		// Always the same event, so it is only there to read.
		FWorldBuilderLineLook Event;
		Event.Text = LOCTEXT("IsActive", "Objective is active");
		Event.Icon = TEXT("TriggerEvent");
		Event.Color = M_Skin.Muted();
		Event.Indent = FixedIndent;
		Event.bWraps = true;
		AddLine(*Column, Event, [this, Part] { Triggers().SelectStatement({ERole::Condition, INDEX_NONE, Part}); });
		AddSection(*Column, Trigger, {Part, ERole::Condition});
	}
	AddSection(*Column, Trigger, {Part, ERole::Action});
}

void UW_WorldBuilderTriggers::AddPartChecks(const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderObjectiveTriggerScreenPrivate;
	const auto AddPart = [this, &Trigger](const EPart Part, const FText& Name)
	{
		Parts().AddCheck(*M_Widgets.Fields, Name, Trigger.GetNeedsAll(Part), [this, Part]
		{
			RunNextTick([this, Part]
			{
				Triggers().EditTrigger(LOCTEXT("ChangeTrigger", "Change trigger"), [Part](FWorldBuilderTrigger& Changed)
				{
					Changed.SetNeedsAll(Part, not Changed.GetNeedsAll(Part));
				});
			});
		}, LOCTEXT("NeedsAllTip", "Off: one of them is enough."));
	};
	AddPart(EPart::Main, LOCTEXT("StartNeedsAll", "Start: all conditions must be true"));
	AddPart(EPart::Complete, LOCTEXT("CompleteNeedsAll", "Complete: all conditions must be true"));
	AddPart(EPart::Fail, LOCTEXT("FailNeedsAll", "Fail: all conditions must be true"));
}

void UW_WorldBuilderTriggers::OpenObjectivePicker()
{
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	if (not Trigger || not Trigger->bIsForObjective)
	{
		return;
	}
	const FWorldBuilderMission& Mission = Document().Mission;
	FWorldBuilderPicker Picker;
	Picker.Title = LOCTEXT("ObjectiveTitle", "Objective");
	Picker.Confirm = LOCTEXT("Choose", "Choose");
	Picker.Empty = LOCTEXT("NoObjective", "No objective is decided by a trigger");
	for (int32 Index = 0; Index < Mission.Objectives.Num(); ++Index)
	{
		if (Mission.Objectives[Index].Kind != EWorldBuilderObjectiveKind::ByTrigger)
		{
			continue;
		}
		if (Trigger->Objective == Index)
		{
			Picker.Chosen = Picker.Rows.Num();
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = FText::Format(LOCTEXT("Decides", "Objective {0}: {1}"), Index + 1, WorldBuilderObjectiveTexts::GetTitle(Mission, Index));
		Row.Choose = [this, Index, Id = Trigger->Id] { Triggers().BindObjective(Id, Index); };
	}
	OpenPicker(MoveTemp(Picker));
}

#undef LOCTEXT_NAMESPACE
