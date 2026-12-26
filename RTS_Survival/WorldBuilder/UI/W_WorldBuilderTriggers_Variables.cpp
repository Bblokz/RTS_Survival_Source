// Copyright (C) Bas Blokzijl - All rights reserved.

// The variables of the map on the trigger screen: below the triggers in the list, with a detail of their own, and in texts.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderUnknownValues.h"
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
	constexpr int32 MostShownUsers = 50;
	constexpr float MostStartWidth = 110.f;

	FText GetTypeName(const EWorldBuilderVariableType Type)
	{
		switch (Type)
		{
		case EWorldBuilderVariableType::YesNo: return LOCTEXT("TypeYesNo", "Yes or no");
		case EWorldBuilderVariableType::Text: return LOCTEXT("TypeText", "Text");
		case EWorldBuilderVariableType::Point: return LOCTEXT("TypePoint", "Point");
		case EWorldBuilderVariableType::Unit: return LOCTEXT("TypeUnit", "Unit, building or force");
		case EWorldBuilderVariableType::Timer: return LOCTEXT("TypeTimer", "Timer");
		default: return LOCTEXT("TypeNumber", "Number");
		}
	}

	/** @return A field that names the same things of the map as the variable, or Count for one that holds no such thing. */
	EWorldBuilderField GetStartField(const EWorldBuilderVariableType Type)
	{
		return Type == EWorldBuilderVariableType::Point ? EWorldBuilderField::Place
			       : Type == EWorldBuilderVariableType::Unit ? EWorldBuilderField::Target : EWorldBuilderField::Count;
	}
}

void UW_WorldBuilderTriggers::AddVariableLines()
{
	using namespace WorldBuilderTriggerVariablesScreenPrivate;
	AddListRow(SectionTop, [this]
	{
		Parts().AddSpaced(*M_Widgets.List, *WidgetTree->ConstructWidget<UHorizontalBox>(), SectionTop);
	});
	AddListRow(ListLineHeight, [this] { AddVariableHeading(); });
	for (const FWorldBuilderVariable& Variable : Document().Mission.Variables)
	{
		if (M_Search.IsEmpty() || Variable.Name.Contains(M_Search))
		{
			const bool bIsChosen = Triggers().GetVariable() && Triggers().GetVariable()->Id == Variable.Id;
			AddListRow(ListLineHeight, [this, Variable] { AddVariableLine(Variable); }, bIsChosen,
			           {WorldBuilderTriggerDrag::EKind::Variable, Variable.Id});
		}
	}
}

void UW_WorldBuilderTriggers::AddVariableHeading()
{
	FWorldBuilderLineLook Heading;
	Heading.Text = LOCTEXT("Variables", "Variables");
	Heading.Icon = WorldBuilderTriggerVariablesScreenPrivate::VariableIcon;
	Heading.Color = M_Skin.Bright();
	Heading.bIsBold = true;
	UHorizontalBox* const Row = AddLine(*M_Widgets.List, Heading, [this] { Triggers().SelectNothing(); });
	if (Triggers().GetCanAddVariable())
	{
		Row->AddChildToHorizontalBox(Parts().MakeSignButton(LOCTEXT("AddSign", "+"), LOCTEXT("AddTip", "New variable (Ctrl + B)"), [this]
		{
			RunNextTick([this] { OpenVariablePicker(); });
		}))->SetVerticalAlignment(VAlign_Center);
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
	M_Lines.Last().Item = {WorldBuilderTriggerDrag::EKind::Variable, Id};
	UTextBlock* const Start = Parts().Steel().MakeText(GetStartText(Variable), RTSSteel::SmallSize, M_Skin.Muted());
	Start->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Start->SetClipping(EWidgetClipping::ClipToBounds);
	USizeBox* const Sized = WidgetTree->ConstructWidget<USizeBox>();
	Sized->SetContent(Start);
	Sized->SetMaxDesiredWidth(WorldBuilderTriggerVariablesScreenPrivate::MostStartWidth);
	Row->AddChildToHorizontalBox(Sized)->SetVerticalAlignment(VAlign_Center);
}

FText UW_WorldBuilderTriggers::GetStartText(const FWorldBuilderVariable& Variable) const
{
	using namespace WorldBuilderTriggerVariablesScreenPrivate;
	switch (Variable.Type)
	{
	case EWorldBuilderVariableType::Number: return FText::AsNumber(Variable.Start);
	case EWorldBuilderVariableType::YesNo: return FText::FromString(WorldBuilderVariables::GetYesNo(Variable.Start != 0));
	case EWorldBuilderVariableType::Text: return FText::FromString(Variable.StartText);
	// Only actions start one.
	case EWorldBuilderVariableType::Timer: return GetTypeName(Variable.Type);
	default:
		return Variable.StartKey == INDEX_NONE ? LOCTEXT("StartsEmpty", "Empty")
			       : WorldBuilderTriggerChoices::Get(Document(), Catalog(), GetStartField(Variable.Type), Variable.StartKey).Name;
	}
}

void UW_WorldBuilderTriggers::OpenVariablePicker()
{
	if (not Triggers().GetCanAddVariable())
	{
		return;
	}
	FWorldBuilderPicker Picker;
	Picker.Title = LOCTEXT("NewVariableTitle", "New variable");
	Picker.Confirm = LOCTEXT("Add", "Add");
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderVariableType::Count); ++Index)
	{
		const EWorldBuilderVariableType Type = static_cast<EWorldBuilderVariableType>(Index);
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = WorldBuilderTriggerVariablesScreenPrivate::GetTypeName(Type);
		Row.Choose = [this, Type] { AddVariable(Type); };
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::AddVariable(const EWorldBuilderVariableType Type)
{
	ClearSearch();
	Triggers().AddVariable(Type);
	FocusName();
}

void UW_WorldBuilderTriggers::ShowVariable(const FWorldBuilderVariable& Variable)
{
	using namespace WorldBuilderTriggerVariablesScreenPrivate;
	const FText Type = GetTypeName(Variable.Type);
	const bool bIsTimer = Variable.Type == EWorldBuilderVariableType::Timer;
	M_Widgets.DetailTitle->SetText(bIsTimer ? Type : FText::Format(LOCTEXT("VariableTitle", "Variable: {0}"), Type));
	AddNameField(FText::FromString(Variable.Name));
	AddStartField(Variable);
	AddVariableUsers(Variable);
}

void UW_WorldBuilderTriggers::AddStartField(const FWorldBuilderVariable& Variable)
{
	UPanelWidget& Body = *M_Widgets.Fields;
	if (Variable.Type == EWorldBuilderVariableType::Timer)
	{
		return;
	}
	if (Variable.Type == EWorldBuilderVariableType::Number)
	{
		AddStartNumber(Variable);
		return;
	}
	Parts().AddNote(Body, LOCTEXT("Start", "Start value"));
	if (Variable.Type == EWorldBuilderVariableType::YesNo)
	{
		const auto MakeChoice = [this, &Variable](const bool bIsYes)
		{
			constexpr bool bIsFinal = true;
			return Parts().MakeButton(FText::FromString(WorldBuilderVariables::GetYesNo(bIsYes)), (Variable.Start != 0) == bIsYes, [this, bIsYes]
			{
				RunNextTick([this, bIsYes] { Triggers().SetVariableStart(bIsYes ? 1 : 0, bIsFinal); });
			});
		};
		Parts().AddButtonRow(Body, {MakeChoice(true), MakeChoice(false)});
		return;
	}
	if (Variable.Type == EWorldBuilderVariableType::Text)
	{
		UWorldBuilderField* const Field = Parts().MakeField(FText::FromString(Variable.StartText));
		Field->InitAction(WorldBuilderVariableLimits::MaxTextLength, [this](const FText& Text)
		{
			constexpr bool bIsFinal = false;
			Triggers().SetVariableStartText(Text.ToString(), bIsFinal);
		}, [this] { Triggers().FinishEdit(); });
		Parts().AddSpaced(Body, *Field, 0.f);
		return;
	}
	Parts().AddSpaced(Body, *Parts().MakeDropdown(GetStartText(Variable), [this]
	{
		RunNextTick([this] { OpenVariableStartPicker(); });
	}), 0.f);
}

void UW_WorldBuilderTriggers::OpenVariableStartPicker()
{
	const FWorldBuilderVariable* const Variable = Triggers().GetVariable();
	const EWorldBuilderField Field = Variable ? WorldBuilderTriggerVariablesScreenPrivate::GetStartField(Variable->Type) : EWorldBuilderField::Count;
	if (Field == EWorldBuilderField::Count)
	{
		return;
	}
	FWorldBuilderPicker Picker;
	Picker.Title = LOCTEXT("Start", "Start value");
	Picker.Confirm = LOCTEXT("Choose", "Choose");
	const auto AddRow = [this, &Picker, Variable](const int32 Key, const FText& Name, const FText& Owner)
	{
		Picker.Chosen = Key == Variable->StartKey ? Picker.Rows.Num() : Picker.Chosen;
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = Name;
		Row.Owner = Owner;
		Row.Choose = [this, Key] { Triggers().SetVariableStartKey(Key); };
	};
	AddRow(INDEX_NONE, LOCTEXT("StartsEmpty", "Empty"), FText());
	for (const FWorldBuilderTriggerChoice& Choice : WorldBuilderTriggerChoices::List(Document(), Catalog(), Field))
	{
		AddRow(Choice.Key, Choice.Name, Choice.Owner);
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::AddStartNumber(const FWorldBuilderVariable& Variable)
{
	using namespace WorldBuilderTriggerVariablesScreenPrivate;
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
}

void UW_WorldBuilderTriggers::AddVariableUsers(const FWorldBuilderVariable& Variable)
{
	using namespace WorldBuilderTriggerVariablesScreenPrivate;
	Parts().AddNote(*M_Widgets.About, LOCTEXT("UsedBy", "Used by"));
	int32 Users = 0;
	for (const FWorldBuilderTrigger& Trigger : Document().Mission.Triggers)
	{
		if (not WorldBuilderVariables::GetIsUsedBy(Trigger, Variable.Id) || ++Users > MostShownUsers)
		{
			continue;
		}
		FWorldBuilderLineLook Look;
		Look.Text = WorldBuilderTriggerChoices::GetTriggerName(Trigger);
		Look.Icon = Trigger.bIsForObjective ? TEXT("Objectives") : TEXT("Triggers");
		Look.Color = Trigger.bIsEnabled ? M_Skin.Bright() : M_Skin.Muted();
		AddLine(*M_Widgets.About, Look, [this, Id = Trigger.Id, VariableId = Variable.Id]
		{
			Triggers().ShowUses({EWorldBuilderField::Variable, VariableId});
			Triggers().SelectTrigger(Id);
		});
	}
	if (Users > MostShownUsers)
	{
		Parts().AddNote(*M_Widgets.About, FText::Format(LOCTEXT("MoreUsers", "and {0} more"), Users - MostShownUsers));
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
	const FWorldBuilderStatementPlace& Place = Triggers().GetPlace();
	for (const FWorldBuilderEventValue& Value : WorldBuilderEventValues::ListFor(*Triggers().GetTrigger(), Place.Role, Place.Part, Place.Index))
	{
		if (Value.bIsPlace)
		{
			// A place has no word for a text.
			continue;
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = Value.Name;
		Row.Value = EWorldBuilderSentenceValue::Units;
		Row.Hint = WorldBuilderUnknownValues::Explain(Document(), Catalog(), *Triggers().GetTrigger(), *Statement, Value.Key, Value.bIsPlace);
		Row.Choose = [this, Id = WorldBuilderVariableTexts::GetIdOfEvent(Value.Key)] { InsertVariable(Id); };
	}
	for (const FWorldBuilderVariable& Variable : Document().Mission.Variables)
	{
		if (Variable.Type == EWorldBuilderVariableType::Point)
		{
			continue;
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = FText::FromString(Variable.Name);
		Row.Choose = [this, Id = Variable.Id] { InsertVariable(Id); };
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::InsertVariable(const int32 Id)
{
	const FWorldBuilderStatement* const Line = Triggers().GetStatement();
	if (not Line)
	{
		return;
	}
	const bool bNeedsGap = not Line->Text.IsEmpty() && not FChar::IsWhitespace(Line->Text[Line->Text.Len() - 1]);
	const FString Longer = Line->Text + (bNeedsGap ? TEXT(" ") : TEXT("")) + WorldBuilderVariableTexts::MakeMark(Id);
	// A full text stays as it is, without half a variable at its end.
	if (Longer.Len() > WorldBuilderStatements::GetMaxTextLength(Line->Kind))
	{
		constexpr bool bIsWarning = true;
		M_Editor->OnNotice.Broadcast(LOCTEXT("TextIsFull", "The text is full: the variable does not fit any more."), bIsWarning);
		return;
	}
	Triggers().EditStatement(LOCTEXT("InsertVariable", "Insert a variable in a text"), [&Longer](FWorldBuilderStatement& Changed)
	{
		Changed.Text = Longer;
	});
}

#undef LOCTEXT_NAMESPACE
