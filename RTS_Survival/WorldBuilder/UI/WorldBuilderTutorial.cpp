// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTutorial.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTutorial"

namespace WorldBuilderTutorialPrivate
{
	constexpr int32 WindowGaps = 9;
	constexpr int32 WindowTurns = 118;
	constexpr float ListWidth = 300.f;
	constexpr float ColumnGap = 18.f;
	constexpr float ChapterGap = 4.f;
	constexpr float PictureSize = 44.f;
	constexpr float PictureGap = 16.f;
	constexpr float EntryGap = 16.f;
}

int32 WorldBuilderTutorials::FindChapter(const TArray<FWorldBuilderTutorialChapter>& Chapters, const EWorldBuilderTool Tool)
{
	const int32 Found = Chapters.IndexOfByPredicate([Tool](const FWorldBuilderTutorialChapter& Chapter) { return Chapter.Tool == Tool; });
	return FMath::Max(Found, 0);
}

FVector2D FWorldBuilderTutorialView::GetWindowSize()
{
	return RTSSteel::PanelSize(WorldBuilderTutorialPrivate::WindowGaps, WorldBuilderTutorialPrivate::WindowTurns);
}

void FWorldBuilderTutorialView::Build(UPanelWidget& Body, const TArray<FWorldBuilderTutorialChapter>& Chapters, const int32 Chapter) const
{
	using namespace WorldBuilderTutorialPrivate;
	if (not Chapters.IsValidIndex(Chapter))
	{
		return;
	}
	UHorizontalBox* const Columns = Parts.Tree.ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* const ColumnsSlot = Cast<UVerticalBoxSlot>(Body.AddChild(Columns)))
	{
		ColumnsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	AddChapterList(*Columns, Chapters, Chapter);
	UScrollBox* const Texts = Parts.Tree.ConstructWidget<UScrollBox>();
	Columns->AddChildToHorizontalBox(Texts)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Parts.AddHeading(*Texts, Chapters[Chapter].Title);
	for (const FWorldBuilderTutorialEntry& Entry : Chapters[Chapter].Entries)
	{
		AddEntry(*Texts, Entry);
	}
	constexpr bool bIsActive = true;
	const bool bHasNext = Chapters.IsValidIndex(Chapter + 1);
	Parts.AddButtonRow(Body, {
		Parts.MakeButton(LOCTEXT("Previous", "Previous"), not bIsActive, [Open = OpenChapter, Chapter] { Open(Chapter - 1); }, Chapter > 0),
		Parts.MakeButton(LOCTEXT("Next", "Next"), bIsActive, [Open = OpenChapter, Chapter] { Open(Chapter + 1); }, bHasNext),
		Parts.MakeButton(LOCTEXT("Close", "Close"), not bIsActive, Close)
	});
}

void FWorldBuilderTutorialView::AddChapterList(UPanelWidget& Columns, const TArray<FWorldBuilderTutorialChapter>& Chapters,
                                               const int32 Chapter) const
{
	using namespace WorldBuilderTutorialPrivate;
	UScrollBox* const List = Parts.Tree.ConstructWidget<UScrollBox>();
	UWidget* ChosenButton = nullptr;
	for (int32 Index = 0; Index < Chapters.Num(); ++Index)
	{
		const bool bIsChosen = Index == Chapter;
		UWidget* const Button = Parts.MakeButton(Chapters[Index].Title, bIsChosen, [Open = OpenChapter, Index] { Open(Index); });
		Parts.AddSpaced(*List, *Button, ChapterGap);
		ChosenButton = bIsChosen ? Button : ChosenButton;
	}
	if (UHorizontalBoxSlot* const ListSlot = Cast<UHorizontalBoxSlot>(Columns.AddChild(Parts.MakeSized(*List, ListWidth, 0.f))))
	{
		ListSlot->SetPadding(FMargin(0.f, 0.f, ColumnGap, 0.f));
	}
	if (ChosenButton)
	{
		constexpr bool bAnimates = false;
		List->ScrollWidgetIntoView(ChosenButton, bAnimates);
	}
}

void FWorldBuilderTutorialView::AddEntry(UPanelWidget& List, const FWorldBuilderTutorialEntry& Entry) const
{
	using namespace WorldBuilderTutorialPrivate;
	UHorizontalBox* const Row = Parts.Tree.ConstructWidget<UHorizontalBox>();
	UTexture2D* const Picture = LoadIcon(Entry.Icon);
	UImage* const Image = Parts.Steel().MakeImage(IsValid(Picture) ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	UHorizontalBoxSlot* const PictureSlot = Row->AddChildToHorizontalBox(Parts.MakeSized(*Image, PictureSize, PictureSize));
	PictureSlot->SetVerticalAlignment(VAlign_Top);
	PictureSlot->SetPadding(FMargin(0.f, 0.f, PictureGap, 0.f));
	UVerticalBox* const Texts = Parts.Tree.ConstructWidget<UVerticalBox>();
	Row->AddChildToHorizontalBox(Texts)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Texts->AddChildToVerticalBox(Parts.Steel().MakeText(Entry.Name, RTSSteel::ValueSize, Parts.Skin.Bright(), true));
	Parts.AddNote(*Texts, Entry.Text);
	Parts.AddSpaced(List, *Row, EntryGap);
}

#undef LOCTEXT_NAMESPACE
