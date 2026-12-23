// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_EnemyAcePlate.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"

namespace EnemyAcePlateConstants
{
	constexpr float PlateWidth = 420.f;
	// Below the top bar of the HUD.
	constexpr float PlateTop = 96.f;
	const FMargin PlatePadding(20.f, 12.f);
	constexpr float LineGap = 5.f;
	constexpr float HealthBarHeight = 12.f;
	constexpr float RadioLineSeconds = 6.f;

	// Plain Roboto, readable at 1280x720 where the HUD is drawn at about two thirds of its size.
	const FName BoldTypeface(TEXT("Bold"));
	const FName RegularTypeface(TEXT("Regular"));
	const FName ItalicTypeface(TEXT("Italic"));
	constexpr int32 NameFontSize = 18;
	constexpr int32 DetailFontSize = 13;

	const FLinearColor PlateColor(0.008f, 0.009f, 0.01f, 0.86f);
	const FLinearColor TextColor = FLinearColor::FromSRGBColor(FColor(0xEC, 0xE8, 0xDC));
	const FLinearColor DimTextColor = FLinearColor::FromSRGBColor(FColor(0xB4, 0xAF, 0xA2));
	const FLinearColor WarningColor = FLinearColor::FromSRGBColor(FColor(0xE0, 0x6A, 0x4A));
	const FLinearColor HealthColor = FLinearColor::FromSRGBColor(FColor(0xB8, 0x32, 0x28));
	const FLinearColor HealthBackColor(0.03f, 0.03f, 0.032f, 1.f);
	const FLinearColor TextShadowColor(0.f, 0.f, 0.f, 0.85f);
	const FVector2D TextShadowOffset(1.f, 1.f);
}

void UW_EnemyAcePlate::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
	// Never takes clicks from the battlefield behind it.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UW_EnemyAcePlate::NativeDestruct()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RadioTimerHandle);
	}
	Super::NativeDestruct();
}

void UW_EnemyAcePlate::BuildWidgetTree()
{
	using namespace EnemyAcePlateConstants;
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	UCanvasPanel* const Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	WidgetTree->RootWidget = Root;
	USizeBox* const WidthBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	WidthBox->SetWidthOverride(PlateWidth);
	UCanvasPanelSlot* const PlateSlot = Root->AddChildToCanvas(WidthBox);
	PlateSlot->SetAnchors(FAnchors(0.5f, 0.f));
	PlateSlot->SetAlignment(FVector2D(0.5f, 0.f));
	PlateSlot->SetPosition(FVector2D(0.f, PlateTop));
	PlateSlot->SetAutoSize(true);

	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Plate->SetBrush(FSlateColorBrush(PlateColor));
	Plate->SetPadding(PlatePadding);
	WidthBox->SetContent(Plate);
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Plate->SetContent(Column);

	M_NameText = AddTextLine(*Column, BoldTypeface, NameFontSize, TextColor);
	AddHealthBar(*Column);
	M_KillText = AddTextLine(*Column, RegularTypeface, DetailFontSize, DimTextColor);
	M_StateText = AddTextLine(*Column, BoldTypeface, DetailFontSize, WarningColor);
	M_RadioText = AddTextLine(*Column, ItalicTypeface, DetailFontSize, TextColor);
	M_StateText->SetVisibility(ESlateVisibility::Collapsed);
	M_RadioText->SetVisibility(ESlateVisibility::Collapsed);
}

void UW_EnemyAcePlate::AddHealthBar(UVerticalBox& Column)
{
	using namespace EnemyAcePlateConstants;
	USizeBox* const HeightBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	HeightBox->SetHeightOverride(HealthBarHeight);
	M_HealthBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass());
	FProgressBarStyle BarStyle;
	BarStyle.SetBackgroundImage(FSlateColorBrush(HealthBackColor));
	BarStyle.SetFillImage(FSlateColorBrush(FLinearColor::White));
	M_HealthBar->SetWidgetStyle(BarStyle);
	M_HealthBar->SetFillColorAndOpacity(HealthColor);
	M_HealthBar->SetPercent(1.f);
	HeightBox->SetContent(M_HealthBar);
	Column.AddChildToVerticalBox(HeightBox)->SetPadding(FMargin(0.f, 0.f, 0.f, LineGap));
}

UTextBlock* UW_EnemyAcePlate::AddTextLine(UVerticalBox& Column, const FName Typeface, const int32 FontSize,
                                          const FLinearColor& Color)
{
	using namespace EnemyAcePlateConstants;
	UTextBlock* const TextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	TextBlock->SetFont(FCoreStyle::GetDefaultFontStyle(Typeface, FontSize));
	TextBlock->SetColorAndOpacity(FSlateColor(Color));
	TextBlock->SetShadowColorAndOpacity(TextShadowColor);
	TextBlock->SetShadowOffset(TextShadowOffset);
	TextBlock->SetJustification(ETextJustify::Center);
	TextBlock->SetAutoWrapText(true);
	Column.AddChildToVerticalBox(TextBlock)->SetPadding(FMargin(0.f, 0.f, 0.f, LineGap));
	return TextBlock;
}

bool UW_EnemyAcePlate::GetAreWidgetsBuilt() const
{
	if (IsValid(M_NameText) && IsValid(M_KillText) && IsValid(M_StateText) && IsValid(M_RadioText)
		&& IsValid(M_HealthBar))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_NameText / M_KillText / M_StateText / M_RadioText / M_HealthBar",
		"UW_EnemyAcePlate::GetAreWidgetsBuilt", this);
	return false;
}

void UW_EnemyAcePlate::SetTextOrCollapse(UTextBlock& TextBlock, const FText& Text)
{
	TextBlock.SetText(Text);
	TextBlock.SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UW_EnemyAcePlate::SetAceName(const FText& DisplayName, const FText& TankName)
{
	if (not GetAreWidgetsBuilt())
	{
		return;
	}
	M_NameText->SetText(FText::Format(NSLOCTEXT("EnemyAce", "PlateName", "{0}  |  {1}"), DisplayName, TankName));
}

void UW_EnemyAcePlate::SetHealth(const float HealthRatio)
{
	if (not GetAreWidgetsBuilt())
	{
		return;
	}
	M_HealthBar->SetPercent(FMath::Clamp(HealthRatio, 0.f, 1.f));
}

void UW_EnemyAcePlate::SetKillCount(const int32 KillCount)
{
	if (not GetAreWidgetsBuilt())
	{
		return;
	}
	M_KillText->SetText(FText::Format(
		NSLOCTEXT("EnemyAce", "PlateKills", "Your tanks destroyed: {0}"), FText::AsNumber(KillCount)));
}

void UW_EnemyAcePlate::SetStateText(const FText& StateText)
{
	if (not GetAreWidgetsBuilt())
	{
		return;
	}
	SetTextOrCollapse(*M_StateText, StateText);
}

void UW_EnemyAcePlate::ShowRadioLine(const FText& Line)
{
	UWorld* const World = GetWorld();
	if (Line.IsEmpty() || not GetAreWidgetsBuilt() || not IsValid(World))
	{
		return;
	}
	SetTextOrCollapse(*M_RadioText, FText::Format(NSLOCTEXT("EnemyAce", "PlateRadio", "\"{0}\""), Line));
	TWeakObjectPtr<UW_EnemyAcePlate> WeakThis(this);
	World->GetTimerManager().SetTimer(M_RadioTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->HideRadioLine();
		}
	}), EnemyAcePlateConstants::RadioLineSeconds, false);
}

void UW_EnemyAcePlate::HideRadioLine()
{
	if (not GetAreWidgetsBuilt())
	{
		return;
	}
	SetTextOrCollapse(*M_RadioText, FText::GetEmpty());
}

bool UW_EnemyAcePlate::GetIsShowingRadioLine() const
{
	return IsValid(M_RadioText) && M_RadioText->GetVisibility() != ESlateVisibility::Collapsed;
}
