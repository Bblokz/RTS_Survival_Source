// Copyright (C) Bas Blokzijl - All rights reserved.

// The controls for numbers that the match works out: a row for each step, and a detail for where a step gets its number.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFormulaTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPanelParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerNumbers"

namespace WorldBuilderTriggerNumbersPrivate
{
	constexpr float OperationWidth = 96.f;
	constexpr float WholeHeight = 0.f;
	constexpr float RowGap = 4.f;
	constexpr float HeadingGap = 6.f;
	constexpr int32 OperationsPerRow = 4;

	TArray<EWorldBuilderOperation> ListOperations()
	{
		TArray<EWorldBuilderOperation> Operations;
		for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderOperation::Count); ++Index)
		{
			Operations.Add(static_cast<EWorldBuilderOperation>(Index));
		}
		return Operations;
	}

	UHorizontalBoxSlot& AddBeside(UHorizontalBox& Row, UWidget& Child, const bool bTakesRest)
	{
		UHorizontalBoxSlot* const Slot = Row.AddChildToHorizontalBox(&Child);
		Slot->SetVerticalAlignment(VAlign_Center);
		if (bTakesRest)
		{
			Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		return *Slot;
	}
}

void UW_WorldBuilderTriggers::AddCalculatedField(UPanelWidget& Body, const FWorldBuilderStatement& Statement,
                                                 const FWorldBuilderFieldInfo& Info)
{
	using namespace WorldBuilderTriggerNumbersPrivate;
	constexpr bool bTakesRest = true;
	const EWorldBuilderField Field = Info.Field;
	const bool bIsMissing = WorldBuilderStatementTexts::GetIsMissing(Document(), Catalog(), Statement, Field, Triggers().GetTrigger());
	UHorizontalBox* const Heading = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* const Label = Parts().Steel().MakeText(Info.Label, RTSSteel::SmallSize, bIsMissing ? M_Skin.Warning() : M_Skin.Muted());
	Parts().AddTip(*Label, FText::Format(LOCTEXT("StaysBetween", "Stays between {0} and {1}."), FMath::RoundToInt32(Info.Min),
	                                     FMath::RoundToInt32(Info.Max)));
	AddBeside(*Heading, *Label, bTakesRest);
	AddBeside(*Heading, *Parts().MakeSignButton(LOCTEXT("WriteSign", "x"), LOCTEXT("WriteTip", "Write the number down instead"), [this, Field]
	{
		RunNextTick([this, Field] { Triggers().WriteNumber(Field); });
	}), not bTakesRest);
	Parts().AddSpaced(Body, *Heading, HeadingGap);
	const TArray<int32> Steps = WorldBuilderNumbers::ListSteps(Statement, Field);
	for (const int32 Step : Steps)
	{
		AddStepRow(Body, Statement.Numbers[Step], Step, Step == Steps[0]);
	}
	constexpr bool bIsActive = false;
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("AddStep", "Calculate further"), bIsActive, [this, Field]
	{
		RunNextTick([this, Field] { OpenSourcePicker([this, Field](const EWorldBuilderStatementKind Source) { Triggers().AddStep(Field, Source); }); });
	}, Triggers().GetCanAddStep(Field))});
}

void UW_WorldBuilderTriggers::AddStepRow(UPanelWidget& Body, const FWorldBuilderNumberStep& Step, const int32 Index, const bool bIsFirst)
{
	using namespace WorldBuilderTriggerNumbersPrivate;
	constexpr bool bTakesRest = true;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (not bIsFirst)
	{
		UWidget* const Operation = Parts().MakeDropdown(WorldBuilderFormulaTexts::GetSign(Step.Operation), [this, Index]
		{
			RunNextTick([this, Index] { OpenOperationPicker(Index); });
		});
		AddBeside(*Row, *Parts().MakeSized(*Operation, OperationWidth, WholeHeight), not bTakesRest).SetPadding(FMargin(0.f, 0.f, RowGap, 0.f));
	}
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	const bool bIsMissing = WorldBuilderStatementTexts::GetIsSourceMissing(Document(), Catalog(), Step.Source, Trigger);
	const TOptional<FLinearColor> Color = bIsMissing ? M_Skin.Warning().GetSpecifiedColor() : TOptional<FLinearColor>();
	const bool bAsks = not WorldBuilderStatements::Get(Step.Source.Kind).Fields.IsEmpty();
	AddBeside(*Row, *Parts().MakeDropdown(WorldBuilderFormulaTexts::GetSource(Document(), Catalog(), Step.Source, Trigger), [this, Index, bAsks]
	{
		RunNextTick([this, Index, bAsks]
		{
			Triggers().SelectStep(Index);
			if (not bAsks)
			{
				// There is nothing to fill in, so the player can only want another source.
				OpenSourcePicker([this](const EWorldBuilderStatementKind Source) { Triggers().ChangeSource(Source); });
			}
		});
	}, Color), bTakesRest);
	if (not bIsFirst)
	{
		AddBeside(*Row, *Parts().MakeSignButton(LOCTEXT("RemoveSign", "x"), LOCTEXT("RemoveTip", "Remove this part"), [this, Index]
		{
			RunNextTick([this, Index] { Triggers().RemoveStep(Index); });
		}), not bTakesRest).SetPadding(FMargin(RowGap, 0.f, 0.f, 0.f));
	}
	Parts().AddSpaced(Body, *Row, RowGap);
}

void UW_WorldBuilderTriggers::ShowSource(const FWorldBuilderStatement& Source)
{
	const FWorldBuilderStatement& Line = *Triggers().GetLine();
	const int32 Step = Triggers().GetStep();
	const EWorldBuilderField Field = Line.Numbers[Step].Field;
	constexpr bool bIsActive = false;
	Parts().AddButtonRow(*M_Widgets.Fields, {
		Parts().MakeButton(LOCTEXT("Back", "< Back"), bIsActive, [this]
		{
			RunNextTick([this] { Triggers().SelectStep(INDEX_NONE); });
		}),
		Parts().MakeButton(LOCTEXT("OtherSource", "Other source"), bIsActive, [this]
		{
			RunNextTick([this] { OpenSourcePicker([this](const EWorldBuilderStatementKind Kind) { Triggers().ChangeSource(Kind); }); });
		})
	});
	if (WorldBuilderNumbers::ListSteps(Line, Field)[0] != Step)
	{
		AddOperationButtons(Step);
	}
	WorldBuilderStatements::ForEachField(Source, [this, &Source](const FWorldBuilderFieldInfo& Info)
	{
		AddField(*M_Widgets.Fields, Source, Info);
	});
	const FWorldBuilderFieldInfo* const Info = WorldBuilderStatements::FindField(Line, Field);
	if (Info)
	{
		Parts().AddNote(*M_Widgets.About, Info->Label);
	}
	UTextBlock* const Formula = Parts().Steel().MakeText(
		WorldBuilderFormulaTexts::Get(Document(), Catalog(), Line, Field, Triggers().GetTrigger()), RTSSteel::ValueSize, M_Skin.Bright());
	Formula->SetAutoWrapText(true);
	Parts().AddSpaced(*M_Widgets.About, *Formula, 0.f);
}

void UW_WorldBuilderTriggers::AddOperationButtons(const int32 Step)
{
	using namespace WorldBuilderTriggerNumbersPrivate;
	const EWorldBuilderOperation Present = Triggers().GetLine()->Numbers[Step].Operation;
	Parts().AddNote(*M_Widgets.Fields, LOCTEXT("Operation", "With the number before it"));
	TArray<UWorldBuilderButton*> Buttons;
	for (const EWorldBuilderOperation Operation : ListOperations())
	{
		UWorldBuilderButton* const Button = Parts().MakeButton(WorldBuilderFormulaTexts::GetSign(Operation), Operation == Present,
		                                                       [this, Step, Operation]
		{
			RunNextTick([this, Step, Operation] { Triggers().SetOperation(Step, Operation); });
		});
		const FText Hint = WorldBuilderFormulaTexts::GetHint(Operation);
		if (not Hint.IsEmpty())
		{
			Parts().AddTip(*Button, Hint);
		}
		Buttons.Add(Button);
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), *M_Widgets.Fields, Buttons, OperationsPerRow);
}

void UW_WorldBuilderTriggers::OpenOperationPicker(const int32 Step)
{
	const FWorldBuilderStatement* const Line = Triggers().GetLine();
	if (not Line || not Line->Numbers.IsValidIndex(Step))
	{
		return;
	}
	FWorldBuilderPicker Picker;
	Picker.Title = LOCTEXT("Operation", "With the number before it");
	Picker.Confirm = LOCTEXT("Choose", "Choose");
	for (const EWorldBuilderOperation Operation : WorldBuilderTriggerNumbersPrivate::ListOperations())
	{
		Picker.Chosen = Operation == Line->Numbers[Step].Operation ? Picker.Rows.Num() : Picker.Chosen;
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = WorldBuilderFormulaTexts::GetSign(Operation);
		Row.Hint = WorldBuilderFormulaTexts::GetHint(Operation);
		Row.Choose = [this, Step, Operation] { Triggers().SetOperation(Step, Operation); };
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::OpenSourcePicker(TFunction<void(EWorldBuilderStatementKind)> Choose)
{
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	if (not Trigger || not Triggers().GetLine())
	{
		return;
	}
	const FWorldBuilderStatementPlace& Place = Triggers().GetPlace();
	const bool bIsInLoop = Place.Role == EWorldBuilderStatementRole::Action
		&& WorldBuilderBlocks::FindLoop(Trigger->GetStatements(Place.Role, Place.Part), Place.Index) != INDEX_NONE;
	FWorldBuilderPicker Picker;
	Picker.Title = LOCTEXT("SourceTitle", "Where the number comes from");
	Picker.Confirm = LOCTEXT("Choose", "Choose");
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		const bool bIsUseless = Info.Kind == EWorldBuilderStatementKind::NumberOfRound && not bIsInLoop;
		if (Info.Role != EWorldBuilderStatementRole::Number || bIsUseless)
		{
			continue;
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Category = Info.Category;
		Row.Name = Info.Name;
		Row.Hint = Info.Hint;
		Row.Words = WorldBuilderStatements::GetSearchWords(Info.Kind);
		Row.Choose = [Choose, Kind = Info.Kind] { Choose(Kind); };
	}
	OpenPicker(MoveTemp(Picker));
}

#undef LOCTEXT_NAMESPACE
