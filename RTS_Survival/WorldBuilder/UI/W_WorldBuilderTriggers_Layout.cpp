// Copyright (C) Bas Blokzijl - All rights reserved.

// The fixed parts of the trigger screen: the bar of commands and the four panels. Docs/WorldBuilder/UILayout.md has the
// measures.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerLayout"

namespace WorldBuilderTriggerLayoutPrivate
{
	constexpr float BarHeight = 74.f;
	constexpr float ButtonGap = 2.f;
	constexpr float GroupGap = 16.f;
	constexpr float DividerHeight = 36.f;
	const FMargin BarPadding(34.f, 10.f, 34.f, 12.f);
	const FLinearColor BackColor(0.012f, 0.014f, 0.016f, 1.f);

	constexpr float PanelTop = 78.f;
	constexpr float PanelLeft = 8.f;
	constexpr float PartGap = 10.f;
	constexpr float ColumnGap = 26.f;
	// Panels grow in steps, so that their rivets stay round; see RTSSteel::PanelSize. What is left of the width goes between them.
	constexpr float ScreenWidth = 1920.f;
	constexpr int32 ListGaps = 2;
	constexpr int32 ListTurns = 151;
	constexpr int32 MiddleGaps = 8;
	constexpr int32 ContentTurns = 62;
	constexpr int32 DetailTurns = 58;
	constexpr int32 ProblemGaps = 2;
	constexpr int32 ProblemTurns = ListTurns;
	constexpr float FieldsShare = 0.54f;

	FVector2D GetListSize() { return RTSSteel::PanelSize(ListGaps, ListTurns); }
	FVector2D GetContentSize() { return RTSSteel::PanelSize(MiddleGaps, ContentTurns); }
	FVector2D GetDetailSize() { return RTSSteel::PanelSize(MiddleGaps, DetailTurns); }
	FVector2D GetProblemSize() { return RTSSteel::PanelSize(ProblemGaps, ProblemTurns); }
	float GetMiddleLeft() { return (ScreenWidth - GetContentSize().X) * 0.5f; }
}

void UW_WorldBuilderTriggers::BuildTree()
{
	using namespace WorldBuilderTriggerLayoutPrivate;
	M_Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = M_Canvas;
	UBorder* const Back = WidgetTree->ConstructWidget<UBorder>();
	Back->SetBrushColor(BackColor);
	Back->SetVisibility(ESlateVisibility::Visible);
	UCanvasPanelSlot* const BackSlot = M_Canvas->AddChildToCanvas(Back);
	BackSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	BackSlot->SetOffsets(FMargin(0.f));
	BuildBar();
	BuildList();
	BuildContent();
	BuildDetail();
	BuildProblems();
}

UVerticalBox* UW_WorldBuilderTriggers::AddPanel(const FVector2D& Position, const FVector2D& Size, TObjectPtr<UTextBlock>& OutTitle,
                                                UTextBlock** OutNote)
{
	UVerticalBox* Body = nullptr;
	UTextBlock* Title = nullptr;
	UWidget* const Panel = Parts().Steel().MakePanel(FText(), FText(), Size, Body, &Title, OutNote);
	Title->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Title->SetClipping(EWidgetClipping::ClipToBounds);
	OutTitle = Title;
	UCanvasPanelSlot* const PanelSlot = M_Canvas->AddChildToCanvas(Panel);
	PanelSlot->SetAutoSize(true);
	PanelSlot->SetPosition(Position);
	return Body;
}

// ------------------------------------------------------------------------------------------------------------- Bar

void UW_WorldBuilderTriggers::BuildBar()
{
	using namespace WorldBuilderTriggerLayoutPrivate;
	UBorder* const Bar = WidgetTree->ConstructWidget<UBorder>();
	Bar->SetBrush(RTSSteel::SliceBrush(M_Skin.Band));
	Bar->SetPadding(BarPadding);
	Bar->SetVerticalAlignment(VAlign_Center);
	M_Widgets.Bar = WidgetTree->ConstructWidget<UHorizontalBox>();
	Bar->SetContent(M_Widgets.Bar);
	UCanvasPanelSlot* const BarSlot = M_Canvas->AddChildToCanvas(Bar);
	BarSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 0.f));
	BarSlot->SetOffsets(FMargin(0.f, 0.f, 0.f, BarHeight));
	for (int32 Index = 0; Index < M_Commands.Num(); ++Index)
	{
		if (*M_Commands[Index].Icon != TEXT('\0'))
		{
			AddCommandButton(Index);
		}
	}
	UTextBlock* const Title = Parts().Steel().MakeText(LOCTEXT("Title", "Triggers"), RTSSteel::StatusSize, M_Skin.Bright(), true);
	Title->SetJustification(ETextJustify::Right);
	UHorizontalBoxSlot* const TitleSlot = M_Widgets.Bar->AddChildToHorizontalBox(Title);
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TitleSlot->SetVerticalAlignment(VAlign_Center);
}

void UW_WorldBuilderTriggers::AddCommandButton(const int32 Index)
{
	using namespace WorldBuilderTriggerLayoutPrivate;
	const FWorldBuilderTriggerCommand& Command = M_Commands[Index];
	if (Command.bStartsGroup)
	{
		UWidget* const Line = Parts().Steel().MakeImage(RTSSteel::RoundedBrush(RTSSteel::DividerColour, RTSSteel::DividerColour));
		UHorizontalBoxSlot* const LineSlot =
			M_Widgets.Bar->AddChildToHorizontalBox(Parts().MakeSized(*Line, RTSSteel::DividerWidth, DividerHeight));
		LineSlot->SetVerticalAlignment(VAlign_Center);
		constexpr float Side = (GroupGap - RTSSteel::DividerWidth) * 0.5f;
		LineSlot->SetPadding(FMargin(Side - ButtonGap, 0.f, Side, 0.f));
	}
	const FText Tip = Command.KeyName.IsEmpty()
		                  ? Command.Name
		                  : FText::Format(LOCTEXT("CommandTip", "{0} ({1})"), Command.Name, Command.KeyName);
	constexpr bool bHasFrame = false;
	UWorldBuilderPictureButton* const Button = Parts().MakePictureButton(Tip, LoadIcon(Command.Icon), bHasFrame, [this, Index]
	{
		RunNextTick(M_Commands[Index].Run);
	});
	UWidget* Shown = Button;
	if (Command.bHasCheckBadge)
	{
		UImage* Badge = nullptr;
		Shown = Parts().MakeBadged(*Button, Badge);
		M_Widgets.CheckBadge = Badge;
	}
	UHorizontalBoxSlot* const ButtonSlot = M_Widgets.Bar->AddChildToHorizontalBox(Shown);
	ButtonSlot->SetVerticalAlignment(VAlign_Center);
	ButtonSlot->SetPadding(FMargin(0.f, 0.f, ButtonGap, 0.f));
	M_CommandButtons.Add(Index, Button);
}

void UW_WorldBuilderTriggers::RefreshBar()
{
	for (const TPair<int32, TWeakObjectPtr<UWorldBuilderPictureButton>>& Entry : M_CommandButtons)
	{
		if (Entry.Value.IsValid())
		{
			constexpr bool bIsActive = false;
			Entry.Value->ShowState(bIsActive, M_Commands[Entry.Key].GetCanRun());
		}
	}
}

// ---------------------------------------------------------------------------------------------------------- Panels

void UW_WorldBuilderTriggers::BuildList()
{
	using namespace WorldBuilderTriggerLayoutPrivate;
	TObjectPtr<UTextBlock> Title = nullptr;
	UTextBlock* Note = nullptr;
	UVerticalBox* const Body = AddPanel(FVector2D(PanelLeft, PanelTop), GetListSize(), Title, &Note);
	Title->SetText(LOCTEXT("ListTitle", "Triggers"));
	M_Widgets.ListNote = Note;
	BuildSearch(*Body);
	M_Widgets.List = WidgetTree->ConstructWidget<UScrollBox>();
	UVerticalBoxSlot* const ListSlot = Body->AddChildToVerticalBox(M_Widgets.List);
	ListSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ListSlot->SetPadding(FMargin(0.f, PartGap, 0.f, 0.f));
}

void UW_WorldBuilderTriggers::BuildContent()
{
	using namespace WorldBuilderTriggerLayoutPrivate;
	UVerticalBox* const Body = AddPanel(FVector2D(GetMiddleLeft(), PanelTop), GetContentSize(), M_Widgets.ContentTitle);
	M_Widgets.Content = WidgetTree->ConstructWidget<UScrollBox>();
	Body->AddChildToVerticalBox(M_Widgets.Content)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
}

void UW_WorldBuilderTriggers::BuildDetail()
{
	using namespace WorldBuilderTriggerLayoutPrivate;
	const FVector2D Position(GetMiddleLeft(), PanelTop + GetContentSize().Y);
	UVerticalBox* const Body = AddPanel(Position, GetDetailSize(), M_Widgets.DetailTitle);
	UHorizontalBox* const Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	Body->AddChildToVerticalBox(Columns)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	const auto AddColumn = [this, Columns](const float Share, const float Left)
	{
		UScrollBox* const Column = WidgetTree->ConstructWidget<UScrollBox>();
		UHorizontalBoxSlot* const ColumnSlot = Columns->AddChildToHorizontalBox(Column);
		FSlateChildSize Size(ESlateSizeRule::Fill);
		Size.Value = Share;
		ColumnSlot->SetSize(Size);
		ColumnSlot->SetPadding(FMargin(Left, 0.f, 0.f, 0.f));
		return Column;
	};
	M_Widgets.Fields = AddColumn(FieldsShare, 0.f);
	M_Widgets.About = AddColumn(1.f - FieldsShare, ColumnGap);
}

void UW_WorldBuilderTriggers::BuildProblems()
{
	using namespace WorldBuilderTriggerLayoutPrivate;
	const FVector2D Position(ScreenWidth - PanelLeft - GetProblemSize().X, PanelTop);
	UTextBlock* Note = nullptr;
	UVerticalBox* const Body = AddPanel(Position, GetProblemSize(), M_Widgets.ProblemTitle, &Note);
	M_Widgets.ProblemTitle->SetText(LOCTEXT("ProblemTitle", "Problems"));
	M_Widgets.ProblemNote = Note;
	M_Widgets.ProblemTabs = WidgetTree->ConstructWidget<UVerticalBox>();
	Body->AddChildToVerticalBox(M_Widgets.ProblemTabs);
	M_Widgets.Problems = WidgetTree->ConstructWidget<UScrollBox>();
	Body->AddChildToVerticalBox(M_Widgets.Problems)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
}

#undef LOCTEXT_NAMESPACE
