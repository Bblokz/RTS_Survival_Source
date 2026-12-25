// Copyright (C) Bas Blokzijl - All rights reserved.

// What the list of the trigger screen shows: all triggers, those that a search finds, or those that use one thing of the map.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerSearch"

namespace WorldBuilderTriggerSearchScreenPrivate
{
	constexpr float SignGap = 6.f;
}

void UW_WorldBuilderTriggers::BuildSearch(UVerticalBox& Body)
{
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	M_Widgets.Search = Parts().MakeField(FText());
	M_Widgets.Search->SetHintText(LOCTEXT("SearchHint", "Search"));
	M_Widgets.Search->InitAction(WorldBuilderTriggerLimits::MaxNameLength, [this](const FText& Text)
	{
		SearchTriggers(Text.ToString());
	}, [] {});
	UHorizontalBoxSlot* const FieldSlot = Row->AddChildToHorizontalBox(M_Widgets.Search);
	FieldSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	FieldSlot->SetVerticalAlignment(VAlign_Center);
	UWidget* const Empty = Parts().MakeSignButton(LOCTEXT("EmptySign", "x"), LOCTEXT("EmptySearch", "Show all triggers (Esc)"), [this]
	{
		RunNextTick([this] { ClearSearch(); });
	});
	UHorizontalBoxSlot* const SignSlot = Row->AddChildToHorizontalBox(Empty);
	SignSlot->SetVerticalAlignment(VAlign_Center);
	SignSlot->SetPadding(FMargin(WorldBuilderTriggerSearchScreenPrivate::SignGap, 0.f, 0.f, 0.f));
	Body.AddChildToVerticalBox(Row);
}

void UW_WorldBuilderTriggers::SearchTriggers(const FString& Text)
{
	M_Search = Text.TrimStartAndEnd();
	if (not M_Widgets.Search->GetText().ToString().Equals(Text, ESearchCase::CaseSensitive))
	{
		M_Widgets.Search->SetText(FText::FromString(Text));
	}
}

void UW_WorldBuilderTriggers::ClearSearch()
{
	SearchTriggers(FString());
	Triggers().ForgetUse();
}

bool UW_WorldBuilderTriggers::GetIsSearching() const
{
	return not M_Search.IsEmpty() || Triggers().GetUse().IsSet();
}

bool UW_WorldBuilderTriggers::GetIsFound(const FWorldBuilderTrigger& Trigger) const
{
	const TOptional<FWorldBuilderTriggerUse> Use = Triggers().GetUse();
	const bool bIsUser = not Use.IsSet() || WorldBuilderTriggerSearch::GetIsUser(Trigger, Use.GetValue());
	return bIsUser && WorldBuilderTriggerSearch::GetHasWords(Document(), Catalog(), Trigger, M_Search);
}

TArray<int32> UW_WorldBuilderTriggers::ListFound() const
{
	TArray<int32> Found;
	for (const FWorldBuilderTrigger& Trigger : Document().Mission.Triggers)
	{
		if (GetIsFound(Trigger))
		{
			Found.Add(Trigger.Id);
		}
	}
	return Found;
}

void UW_WorldBuilderTriggers::RemoveChosen(const TFunctionRef<bool()> Remove)
{
	const bool bIsOneOfList = GetIsSearching() && Triggers().GetFocus() == EWorldBuilderTriggerFocus::Trigger;
	const int32 Place = ListFound().Find(Triggers().GetSelectedTrigger());
	if (not Remove() || not bIsOneOfList)
	{
		return;
	}
	const TArray<int32> Left = ListFound();
	Triggers().SelectTrigger(Left.IsEmpty() ? INDEX_NONE : Left[FMath::Clamp(Place, 0, Left.Num() - 1)]);
}

void UW_WorldBuilderTriggers::DeleteChosen()
{
	RemoveChosen([this] { return Triggers().DeleteSelected(); });
}

void UW_WorldBuilderTriggers::CutChosen()
{
	RemoveChosen([this] { return Triggers().Cut(); });
}

void UW_WorldBuilderTriggers::PasteCopy()
{
	ShowPasted(Triggers().Paste());
}

void UW_WorldBuilderTriggers::DuplicateChosen()
{
	ShowPasted(Triggers().Duplicate());
}

void UW_WorldBuilderTriggers::ShowPasted(const bool bIsPasted)
{
	// A pasted line leaves its trigger where it is.
	const bool bIsTrigger = bIsPasted && Triggers().GetFocus() == EWorldBuilderTriggerFocus::Trigger;
	if (bIsTrigger && not ListFound().Contains(Triggers().GetSelectedTrigger()))
	{
		ClearSearch();
	}
}

void UW_WorldBuilderTriggers::AddUseLine()
{
	const TOptional<FWorldBuilderTriggerUse> Use = Triggers().GetUse();
	if (not Use.IsSet())
	{
		return;
	}
	const FText Name = WorldBuilderTriggerSearch::Describe(Document(), Catalog(), *Use).Name;
	FWorldBuilderLineLook Look;
	Look.Text = FText::Format(LOCTEXT("Uses", "Uses: {0}"), Name);
	Look.Color = M_Skin.Accept();
	UHorizontalBox* const Row = AddLine(*M_Widgets.List, Look, [] {});
	Row->AddChildToHorizontalBox(Parts().MakeSignButton(LOCTEXT("ForgetSign", "x"), LOCTEXT("ForgetUse", "Show all triggers (Esc)"), [this]
	{
		RunNextTick([this] { Triggers().ForgetUse(); });
	}))->SetVerticalAlignment(VAlign_Center);
}

#undef LOCTEXT_NAMESPACE
