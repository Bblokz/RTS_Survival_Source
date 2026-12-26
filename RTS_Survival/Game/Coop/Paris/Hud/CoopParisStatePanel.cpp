// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisStatePanel.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

#define LOCTEXT_NAMESPACE "CoopParisStatePanel"

namespace CoopParisStatePanelPrivate
{
	// The frame of Warsaw's plate in the same panel.
	const FMargin FramePadding(14.f, 9.f, 14.f, 11.f);
	const FLinearColor FrameFill(0.03f, 0.04f, 0.05f, 0.35f);
	const FLinearColor FrameRim(0.f, 0.9f, 1.f, 0.28f);

	// Sizes for the mission panel of the tactical map, which is about 332 wide.
	constexpr float BarHeight = 14.f;
	constexpr float NotchWidth = 2.f;
	constexpr float MarkSize = 14.f;
	constexpr int32 HeadlineSize = 16;
	constexpr int32 PercentSize = 18;
	constexpr int32 LineSize = 14;
	// The notches stand at 25, 50 and 75 percent.
	constexpr int32 BarParts = 4;
	constexpr float FilledPerShare = 1000.f;
	const FMargin RowGap(0.f, 6.f, 0.f, 0.f);
	const FMargin MarkGap(0.f, 0.f, 8.f, 0.f);
	const FMargin SpeedGap(0.f, 0.f, 12.f, 0.f);

	const FLinearColor BarBack(0.01f, 0.012f, 0.015f, 1.f);
	const FLinearColor NotchColour(0.6f, 0.6f, 0.56f, 0.9f);
	const FLinearColor SovietRed = FLinearColor::FromSRGBColor(FColor(0xc8, 0x3a, 0x2e));
	const FLinearColor PlayerBlue = FLinearColor::FromSRGBColor(FColor(0x5f, 0xa8, 0xdc));
	const FLinearColor GrowthPurple = FLinearColor::FromSRGBColor(FColor(0xb0, 0x74, 0xd8));
	const FLinearColor FreeGrey = FLinearColor::FromSRGBColor(FColor(0xa8, 0xa8, 0xa0));

	FLinearColor GetColour(const ECoopParisCrownLook Look)
	{
		switch (Look)
		{
		case ECoopParisCrownLook::Players: return PlayerBlue;
		case ECoopParisCrownLook::Soviets: return SovietRed;
		case ECoopParisCrownLook::Swallowed: return GrowthPurple;
		default: return FreeGrey;
		}
	}

	/** Colour alone is not enough for everybody. */
	FText GetStateText(const ECoopParisCrownLook Look, const bool bIsAttacked)
	{
		if (bIsAttacked && Look == ECoopParisCrownLook::Players)
		{
			return LOCTEXT("Attacked", "Attacked");
		}
		switch (Look)
		{
		case ECoopParisCrownLook::Players: return LOCTEXT("Ours", "Ours");
		case ECoopParisCrownLook::Soviets: return LOCTEXT("Soviet", "Soviet");
		case ECoopParisCrownLook::Swallowed: return LOCTEXT("Overgrown", "Overgrown");
		default: return LOCTEXT("Free", "Free");
		}
	}

	FText GetSpeedText(const ECoopParisHoldSpeed Speed)
	{
		switch (Speed)
		{
		case ECoopParisHoldSpeed::Falling: return LOCTEXT("Falling", "Falling");
		case ECoopParisHoldSpeed::FallingFast: return LOCTEXT("FallingFast", "Falling fast");
		default: return LOCTEXT("Steady", "Not falling");
		}
	}

	FSlateBrush MakeMark(const FLinearColor& Colour)
	{
		FSlateBrush Brush = RTSSteel::RoundedBrush(Colour, FLinearColor::Black);
		Brush.ImageSize = FVector2D(MarkSize, MarkSize);
		return Brush;
	}

	void AddRow(UPanelWidget& Column, UWidget& Row)
	{
		if (UVerticalBoxSlot* const RowSlot = Cast<UVerticalBoxSlot>(Column.AddChild(&Row)))
		{
			RowSlot->SetPadding(RowGap);
		}
	}
}

void UCoopParisStatePanel::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	M_Skin.Load();
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	UOverlay* const Layers = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Layers;
	AddFrame(*Layers);
	UOverlaySlot* const ColumnSlot = Layers->AddChildToOverlay(Column);
	ColumnSlot->SetHorizontalAlignment(HAlign_Fill);
	ColumnSlot->SetPadding(CoopParisStatePanelPrivate::FramePadding);
	M_HoldLines = WidgetTree->ConstructWidget<UVerticalBox>();
	M_HoldLines->SetVisibility(ESlateVisibility::Collapsed);
	Column->AddChildToVerticalBox(M_HoldLines);
	AddHeadline(*M_HoldLines);
	AddHoldBar(*M_HoldLines);
	AddCrowns(*M_HoldLines);
	M_StateLines = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(M_StateLines);
	RefreshVisibility();
}

FLinearColor UCoopParisStatePanel::GetCrownColour(const ECoopParisCrownLook Look)
{
	return CoopParisStatePanelPrivate::GetColour(Look);
}

void UCoopParisStatePanel::AddFrame(UOverlay& Layers) const
{
	using namespace CoopParisStatePanelPrivate;
	UImage* const Pane = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("M_Frame"));
	Pane->SetBrush(RTSSteel::RoundedBrush(FrameFill, FrameRim));
	UOverlaySlot* const PaneSlot = Layers.AddChildToOverlay(Pane);
	PaneSlot->SetHorizontalAlignment(HAlign_Fill);
	PaneSlot->SetVerticalAlignment(VAlign_Fill);
}

void UCoopParisStatePanel::RefreshVisibility()
{
	const bool bHasContent = (M_Shown.IsSet() && M_Shown.GetValue().bIsShown) || not M_ShownLines.IsEmpty();
	SetVisibility(bHasContent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

bool UCoopParisStatePanel::GetIsValidParts() const
{
	if (IsValid(M_HoldLines) && IsValid(M_StateLines) && IsValid(M_HoldBar) && IsValid(M_PercentText)
		&& IsValid(M_SpeedText))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_HoldLines"), TEXT("GetIsValidParts"), this);
	return false;
}

void UCoopParisStatePanel::AddHeadline(UPanelWidget& Column)
{
	using namespace CoopParisStatePanelPrivate;
	constexpr bool bIsBold = true;
	const FRTSSteelParts Steel{*WidgetTree, M_Skin};
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UHorizontalBoxSlot* const NameSlot = Row->AddChildToHorizontalBox(
		Steel.MakeText(LOCTEXT("SovietHold", "Soviet hold"), HeadlineSize, M_Skin.Bright(), bIsBold));
	NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NameSlot->SetVerticalAlignment(VAlign_Center);
	M_SpeedText = Steel.MakeText(FText(), LineSize, M_Skin.Muted());
	UHorizontalBoxSlot* const SpeedSlot = Row->AddChildToHorizontalBox(M_SpeedText);
	SpeedSlot->SetPadding(SpeedGap);
	SpeedSlot->SetVerticalAlignment(VAlign_Center);
	M_PercentText = Steel.MakeText(FText(), PercentSize, M_Skin.Bright(), bIsBold);
	Row->AddChildToHorizontalBox(M_PercentText)->SetVerticalAlignment(VAlign_Center);
	Column.AddChild(Row);
}

void UCoopParisStatePanel::AddHoldBar(UPanelWidget& Column)
{
	using namespace CoopParisStatePanelPrivate;
	USizeBox* const Sized = WidgetTree->ConstructWidget<USizeBox>();
	Sized->SetHeightOverride(BarHeight);
	UOverlay* const Layers = WidgetTree->ConstructWidget<UOverlay>();
	Sized->SetContent(Layers);
	M_HoldBar = WidgetTree->ConstructWidget<UProgressBar>();
	FProgressBarStyle Style;
	Style.SetBackgroundImage(FSlateColorBrush(BarBack));
	Style.SetFillImage(FSlateColorBrush(FLinearColor::White));
	M_HoldBar->SetWidgetStyle(Style);
	M_HoldBar->SetFillColorAndOpacity(SovietRed);
	UOverlaySlot* const BarSlot = Layers->AddChildToOverlay(M_HoldBar);
	BarSlot->SetHorizontalAlignment(HAlign_Fill);
	BarSlot->SetVerticalAlignment(VAlign_Fill);
	UHorizontalBox* const Notches = WidgetTree->ConstructWidget<UHorizontalBox>();
	UOverlaySlot* const NotchesSlot = Layers->AddChildToOverlay(Notches);
	NotchesSlot->SetHorizontalAlignment(HAlign_Fill);
	NotchesSlot->SetVerticalAlignment(VAlign_Fill);
	for (int32 Part = 0; Part < BarParts; ++Part)
	{
		// Every part ends with its notch; the last one has the end of the bar instead.
		UImage* const Notch = WidgetTree->ConstructWidget<UImage>();
		FSlateBrush Brush = FSlateColorBrush(Part < BarParts - 1 ? NotchColour : FLinearColor::Transparent);
		Brush.ImageSize = FVector2D(NotchWidth, BarHeight);
		Notch->SetBrush(Brush);
		UHorizontalBoxSlot* const NotchSlot = Notches->AddChildToHorizontalBox(Notch);
		NotchSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NotchSlot->SetHorizontalAlignment(HAlign_Right);
		NotchSlot->SetVerticalAlignment(VAlign_Fill);
	}
	AddRow(Column, *Sized);
}

void UCoopParisStatePanel::AddCrowns(UPanelWidget& Column)
{
	using namespace CoopParisStatePanelPrivate;
	const FRTSSteelParts Steel{*WidgetTree, M_Skin};
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		FCoopParisCrownCell& Cell = M_Crowns[Index];
		UHorizontalBox* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
		Cell.Mark = Steel.MakeImage(MakeMark(FreeGrey));
		UHorizontalBoxSlot* const MarkSlot = Line->AddChildToHorizontalBox(Cell.Mark);
		MarkSlot->SetPadding(MarkGap);
		MarkSlot->SetVerticalAlignment(VAlign_Center);
		UHorizontalBoxSlot* const NameSlot =
			Line->AddChildToHorizontalBox(Steel.MakeText(
				CoopParisHudModel::GetShortPlace(CoopParis::CrownAt(Index)), LineSize, M_Skin.Bright()));
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Cell.State = Steel.MakeText(FText(), LineSize, M_Skin.Muted());
		Line->AddChildToHorizontalBox(Cell.State);
		AddRow(Column, *Line);
	}
}

void UCoopParisStatePanel::ShowBar(const FCoopParisBar& Bar)
{
	using namespace CoopParisStatePanelPrivate;
	if ((M_Shown.IsSet() && M_Shown.GetValue() == Bar) || not GetIsValidParts())
	{
		return;
	}
	M_Shown = Bar;
	M_HoldLines->SetVisibility(Bar.bIsShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	M_HoldBar->SetPercent(Bar.Filled / FilledPerShare);
	M_PercentText->SetText(FText::Format(INVTEXT("{0}%"), Bar.Percent));
	M_SpeedText->SetText(GetSpeedText(Bar.Speed));
	M_SpeedText->SetColorAndOpacity(Bar.Speed == ECoopParisHoldSpeed::Steady ? M_Skin.Muted() : M_Skin.Accept());
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		ShowCrown(Index, Bar.Crowns[Index], (Bar.Attacked & CoopParis::Bit(CoopParis::CrownAt(Index))) != 0);
	}
	RefreshVisibility();
}

void UCoopParisStatePanel::ShowCrown(const int32 Index, const ECoopParisCrownLook Look, const bool bIsAttacked)
{
	using namespace CoopParisStatePanelPrivate;
	const FCoopParisCrownCell& Cell = M_Crowns[Index];
	if (not IsValid(Cell.Mark) || not IsValid(Cell.State))
	{
		return;
	}
	const FLinearColor Colour = GetColour(Look);
	const bool bIsAlarm = bIsAttacked && Look == ECoopParisCrownLook::Players;
	Cell.Mark->SetBrush(MakeMark(Colour));
	Cell.State->SetText(GetStateText(Look, bIsAttacked));
	Cell.State->SetColorAndOpacity(bIsAlarm ? M_Skin.Warning() : FSlateColor(Colour));
}

void UCoopParisStatePanel::ShowLines(const TArray<FCoopParisStateLine>& Lines)
{
	using namespace CoopParisStatePanelPrivate;
	if (M_ShownLines == Lines || not GetIsValidParts())
	{
		return;
	}
	M_ShownLines = Lines;
	RefreshVisibility();
	M_StateLines->ClearChildren();
	const FRTSSteelParts Steel{*WidgetTree, M_Skin};
	for (const FCoopParisStateLine& Line : Lines)
	{
		UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		UHorizontalBoxSlot* const LabelSlot =
			Row->AddChildToHorizontalBox(Steel.MakeText(Line.Label, LineSize, M_Skin.Bright()));
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Row->AddChildToHorizontalBox(Steel.MakeText(Line.Value, LineSize, GetLineColour(Line.Look)));
		AddRow(*M_StateLines, *Row);
	}
}

FSlateColor UCoopParisStatePanel::GetLineColour(const ECoopParisLineLook Look) const
{
	switch (Look)
	{
	case ECoopParisLineLook::Done: return M_Skin.Accept();
	case ECoopParisLineLook::Danger: return M_Skin.Warning();
	default: return M_Skin.Bright();
	}
}

#undef LOCTEXT_NAMESPACE
