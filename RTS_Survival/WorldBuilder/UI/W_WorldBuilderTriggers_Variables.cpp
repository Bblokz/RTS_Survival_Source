// Copyright (C) Bas Blokzijl - All rights reserved.

// The variables of the map on the trigger screen: below the triggers in the list, with a detail of their own, and in texts.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderNumberRow.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerVariables"

namespace WorldBuilderTriggerVariablesScreenPrivate
{
	const TCHAR* const VariableIcon = TEXT("TriggerVariable");
	constexpr float SectionTop = 12.f;
	// Of the slider; more can be typed.
	constexpr float LeastUsefulStart = -10.f;
	constexpr float MostUsefulStart = 50.f;
}

void UW_WorldBuilderTriggers::AddVariableLines()
{
	using namespace WorldBuilderTriggerVariablesScreenPrivate;
	const TArray<FWorldBuilderVariable>& Variables = Document().Mission.Variables;
	Parts().AddSpaced(*M_Widgets.List, *WidgetTree->ConstructWidget<UHorizontalBox>(), SectionTop);
	FWorldBuilderLineLook Heading;
	Heading.Text = LOCTEXT("Variables", "Variables");
	Heading.Icon = VariableIcon;
	Heading.Color = M_Skin.Bright();
	Heading.bIsBold = true;
	UHorizontalBox* const Row = AddLine(*M_Widgets.List, Heading, [this] { Triggers().SelectNothing(); });
	if (Triggers().GetCanAddVariable())
	{
		Row->AddChildToHorizontalBox(Parts().MakeSignButton(LOCTEXT("AddSign", "+"), LOCTEXT("AddTip", "New variable (Ctrl + B)"), [this]
		{
			RunNextTick([this] { AddVariable(); });
		}))->SetVerticalAlignment(VAlign_Center);
	}
	for (const FWorldBuilderVariable& Variable : Variables)
	{
		if (M_Search.IsEmpty() || Variable.Name.Contains(M_Search))
		{
			AddVariableLine(Variable);
		}
	}
}

void UW_WorldBuilderTriggers::AddVariableLine(const FWorldBuilderVariable& Variable)
{
	const int32 Id = Variable.Id;
	const FWorldBuilderVariable* const Chosen = Triggers().GetVariable();
	FWorldBuilderLineLook Look;
	Look.Text = FText::FromString(Variable.Name);
	Look.Color = M_Skin.Bright();
	Look.bIsChosen = Chosen && Chosen->Id == Id;
	UHorizontalBox* const Row = AddLine(*M_Widgets.List, Look, [this, Id] { Triggers().SelectVariable(Id); });
	UTextBlock* const Start = Parts().Steel().MakeText(FText::AsNumber(Variable.Start), RTSSteel::SmallSize, M_Skin.Muted());
	Row->AddChildToHorizontalBox(Start)->SetVerticalAlignment(VAlign_Center);
}

void UW_WorldBuilderTriggers::AddVariable()
{
	ClearSearch();
	Triggers().AddVariable();
	FocusName();
}

void UW_WorldBuilderTriggers::ShowVariable(const FWorldBuilderVariable& Variable)
{
	using namespace WorldBuilderTriggerVariablesScreenPrivate;
	M_Widgets.DetailTitle->SetText(LOCTEXT("VariableTitle", "Variable"));
	AddNameField(FText::FromString(Variable.Name));
	FWorldBuilderNumberSetup Start;
	Start.Label = LOCTEXT("Start", "Start value");
	Start.Min = -WorldBuilderVariableLimits::MaxValue;
	Start.Max = WorldBuilderVariableLimits::MaxValue;
	Start.SliderMin = LeastUsefulStart;
	Start.SliderMax = MostUsefulStart;
	Start.Value = Variable.Start;
	Start.Action = [this](const float Value, const bool bIsFinal)
	{
		Triggers().SetVariableStart(FMath::RoundToInt32(Value), bIsFinal);
	};
	WorldBuilderNumberRow::Add(Parts(), *M_Widgets.Fields, Start);
	Parts().AddNote(*M_Widgets.About, LOCTEXT("UsedBy", "Used by"));
	for (const FWorldBuilderTrigger& Trigger : Document().Mission.Triggers)
	{
		if (not WorldBuilderVariables::GetIsUsedBy(Trigger, Variable.Id))
		{
			continue;
		}
		FWorldBuilderLineLook Look;
		Look.Text = WorldBuilderTriggerChoices::GetTriggerName(Document().Mission, Trigger.Id);
		Look.Icon = Trigger.bIsForObjective ? TEXT("Objectives") : TEXT("Triggers");
		Look.Color = Trigger.bIsEnabled ? M_Skin.Bright() : M_Skin.Muted();
		AddLine(*M_Widgets.About, Look, [this, Id = Trigger.Id, VariableId = Variable.Id]
		{
			Triggers().ShowUses({EWorldBuilderField::Variable, VariableId});
			Triggers().SelectTrigger(Id);
		});
	}
}

void UW_WorldBuilderTriggers::OpenTextVariablePicker()
{
	const FWorldBuilderStatement* const Statement = Triggers().GetStatement();
	if (not Statement)
	{
		return;
	}
	FWorldBuilderPicker Picker;
	Picker.Title = LOCTEXT("InsertTitle", "Insert a variable");
	Picker.Confirm = LOCTEXT("Insert", "Insert");
	Picker.Empty = LOCTEXT("NoVariables", "No variables. Make one with Ctrl + B.");
	for (const FWorldBuilderVariable& Variable : Document().Mission.Variables)
	{
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = FText::FromString(Variable.Name);
		Row.Choose = [this, Id = Variable.Id] { InsertVariable(Id); };
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::InsertVariable(const int32 Id)
{
	Triggers().EditStatement(LOCTEXT("InsertVariable", "Insert a variable in a text"), [Id](FWorldBuilderStatement& Changed)
	{
		const FString Mark = WorldBuilderVariableTexts::MakeMark(Id);
		const bool bNeedsGap = not Changed.Text.IsEmpty() && not FChar::IsWhitespace(Changed.Text[Changed.Text.Len() - 1]);
		const FString Longer = Changed.Text + (bNeedsGap ? TEXT(" ") : TEXT("")) + Mark;
		// A full text stays as it is, without half a variable at its end.
		Changed.Text = Longer.Len() <= WorldBuilderStatements::GetMaxTextLength(Changed.Kind) ? Longer : Changed.Text;
	});
}

#undef LOCTEXT_NAMESPACE
