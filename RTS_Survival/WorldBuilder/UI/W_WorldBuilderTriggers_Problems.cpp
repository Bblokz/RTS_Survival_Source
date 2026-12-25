// Copyright (C) Bas Blokzijl - All rights reserved.

// The right side of the trigger screen: what is wrong with the triggers of the map.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerProblems"

namespace WorldBuilderTriggerProblemsPrivate
{
	constexpr float LineGap = 4.f;
	// Nobody reads more at once, and each line is several widgets.
	constexpr int32 MaxShown = 100;
	const FMargin LinePadding(8.f, 6.f);
	const FLinearColor HoveredRim(0.2f, 0.45f, 0.8f, 1.f);
}

void UW_WorldBuilderTriggers::RefreshProblems()
{
	const float Scroll = M_Widgets.Problems->GetScrollOffset();
	M_Widgets.Problems->ClearChildren();
	M_Widgets.ProblemTitle->SetText(LOCTEXT("ProblemTitle", "Problems"));
	M_Widgets.ProblemNote->SetText(M_Issues.IsEmpty() ? FText() : FText::AsNumber(M_Issues.Num()));
	if (M_Issues.IsEmpty())
	{
		Parts().AddNote(*M_Widgets.Problems, LOCTEXT("NoProblems", "No problems"));
		return;
	}
	// What does not work stands above the advice; the triggers keep the order of the list.
	int32 Shown = 0;
	for (const bool bShowsErrors : {true, false})
	{
		for (const FWorldBuilderTriggerIssue& Found : M_Issues)
		{
			const bool bIsShown = Found.Issue.bIsError == bShowsErrors && Shown < WorldBuilderTriggerProblemsPrivate::MaxShown;
			if (bIsShown)
			{
				AddProblem(Found);
				++Shown;
			}
		}
	}
	if (Shown < M_Issues.Num())
	{
		Parts().AddNote(*M_Widgets.Problems, FText::Format(LOCTEXT("MoreProblems", "and {0} more"), M_Issues.Num() - Shown));
	}
	M_Widgets.Problems->SetScrollOffset(Scroll);
}

void UW_WorldBuilderTriggers::AddProblem(const FWorldBuilderTriggerIssue& Found)
{
	const FText Name = Found.TriggerId == INDEX_NONE ? FText()
	                                                 : WorldBuilderTriggerChoices::GetTriggerName(Document().Mission, Found.TriggerId);
	AddNotice(Name, Found.Short, Found.Issue.bIsError ? M_Skin.Warning() : M_Skin.Muted(), [this, Id = Found.TriggerId, Place = Found.Place]
	{
		SelectProblem(Id, Place);
	});
}

void UW_WorldBuilderTriggers::AddNotice(const FText& Name, const FText& Words, const FSlateColor& Color, TFunction<void()> Select)
{
	using namespace WorldBuilderTriggerProblemsPrivate;
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	if (not Name.IsEmpty())
	{
		UTextBlock* const Title = Parts().Steel().MakeText(Name, RTSSteel::SmallSize, M_Skin.Bright(), true);
		Title->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Title->SetClipping(EWidgetClipping::ClipToBounds);
		Column->AddChildToVerticalBox(Title);
	}
	UTextBlock* const Text = Parts().Steel().MakeText(Words, RTSSteel::SmallSize, Color);
	Text->SetAutoWrapText(true);
	Column->AddChildToVerticalBox(Text);

	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush Rest = RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim);
	const FSlateBrush Hovered = RTSSteel::RoundedBrush(RTSSteel::PlainFill, HoveredRim);
	Button->SetStyle(RTSSteel::ButtonLook(Rest, Hovered, Hovered));
	Button->SetContent(Column);
	if (UButtonSlot* const ColumnSlot = Cast<UButtonSlot>(Column->Slot))
	{
		ColumnSlot->SetPadding(LinePadding);
		ColumnSlot->SetHorizontalAlignment(HAlign_Fill);
	}
	Button->InitAction([this, Select] { RunNextTick(Select); });
	Parts().AddSpaced(*M_Widgets.Problems, *Button, LineGap);
	M_Lines.Add({Button, MoveTemp(Select)});
}

void UW_WorldBuilderTriggers::SelectProblem(const int32 TriggerId, const FWorldBuilderStatementPlace& Place)
{
	// A force or objective that waits in vain belongs to no trigger, and one of the last match can be gone.
	if (TriggerId == INDEX_NONE)
	{
		return;
	}
	const FWorldBuilderTrigger* const Trigger = WorldBuilderTriggers::Find(Document().Mission, TriggerId);
	if (Trigger && not GetIsFound(*Trigger))
	{
		ClearSearch();
	}
	Triggers().SelectTrigger(TriggerId);
	Triggers().SelectStatement(Place);
}

#undef LOCTEXT_NAMESPACE
