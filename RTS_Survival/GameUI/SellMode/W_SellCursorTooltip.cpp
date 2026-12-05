// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_SellCursorTooltip.h"

#include "SellModeUIStyle.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/RichTextBlock.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Player/SellMode/RTSSellTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace SellCursorTooltipLayout
{
	// Above the HUD and the placement panel (3); below the camera tour skip prompt (8).
	constexpr int32 ViewportZOrder = 4;
	// Slate units from the cursor tip to the plate's corner: clear of the arrow cursor itself.
	const FVector2D CursorOffset(24.f, 22.f);
	// Kept free between the plate and the viewport edge before the plate flips to the other side of the cursor.
	constexpr float EdgeMargin = 8.f;
	constexpr float FadeInSeconds = 0.1f;

	constexpr float PanelMinWidth = 230.f;
	// The idle badge (no structure under the cursor) is only as wide as its title and hint.
	constexpr float IdleMinWidth = 0.f;
	constexpr float PanelMaxWidth = 320.f;
	const FMargin PanelPadding(14.f, 9.f, 14.f, 11.f);
	const FVector2D GrooveSize(1.f, 2.f);
	const FMargin GroovePadding(0.f, 6.f, 0.f, 6.f);
	const FMargin DetailPadding(0.f, 2.f, 0.f, 0.f);
	const FMargin WarningPadding(0.f, 3.f, 0.f, 0.f);
	// Warnings wrap here so a long storage line never stretches the plate past its max width.
	const float WarningWrapAt = PanelMaxWidth - PanelPadding.Left - PanelPadding.Right;
	constexpr float HintGap = 12.f;
	constexpr int32 HintsPerRow = 2;
	const FMargin HintRowPadding(0.f, 1.f, 0.f, 1.f);
	const FMargin KeyCapGap(0.f, 0.f, 3.f, 0.f);
	const FMargin KeyCapPadding(6.f, 1.f, 6.f, 2.f);
	constexpr float KeyCapMinWidth = 26.f;
	const FMargin HintActionPadding(4.f, 0.f, 0.f, 0.f);

	constexpr int32 TitleFontSize = 10;
	constexpr int32 TitleLetterSpacing = 180;
	constexpr int32 NameFontSize = 15;
	constexpr int32 SmallFontSize = 11;
	constexpr int32 KeyCapFontSize = 9;
}

namespace SellCursorTooltipText
{
	const FText SellModeTitle = NSLOCTEXT("RTSSell", "TooltipModeTitle", "SELL MODE");
	const FText SellTitle = NSLOCTEXT("RTSSell", "TooltipSellTitle", "SELL");
	const FText CannotSellTitle = NSLOCTEXT("RTSSell", "TooltipRefusedTitle", "CANNOT SELL");
	const FText KeyLeftMouse = NSLOCTEXT("RTSSell", "KeyLMB", "LMB");
	const FText KeyRightMouse = NSLOCTEXT("RTSSell", "KeyRMB", "RMB");
	const FText ActionSell = NSLOCTEXT("RTSSell", "ActionSell", "Sell");
	const FText ActionSellConfirm = NSLOCTEXT("RTSSell", "ActionSellConfirm", "Sell...");
	const FText ActionExit = NSLOCTEXT("RTSSell", "ActionExit", "Exit");
}

namespace SellCursorTooltipHelpers
{
	FSellTooltipKeyHint MakeHint(const FText& Key, const FText& Action)
	{
		FSellTooltipKeyHint Hint;
		Hint.Keys.Add(Key);
		Hint.Action = Action;
		return Hint;
	}

	// The tooltip is refreshed every frame; setting an equal text would still re-layout it.
	template <typename TextWidgetType>
	void SetTextIfChanged(TextWidgetType* const TextWidget, const FText& NewText)
	{
		if (not IsValid(TextWidget) || TextWidget->GetText().EqualTo(NewText))
		{
			return;
		}
		TextWidget->SetText(NewText);
	}
}

void UW_SellCursorTooltip::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UW_SellCursorTooltip::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (not bM_IsShown || M_FadeAlpha >= 1.f)
	{
		return;
	}
	M_FadeAlpha = FMath::Min(1.f, M_FadeAlpha + InDeltaTime / SellCursorTooltipLayout::FadeInSeconds);
	SetRenderOpacity(M_FadeAlpha);
}

void UW_SellCursorTooltip::ShowIdle()
{
	using namespace SellCursorTooltipText;
	using namespace SellCursorTooltipHelpers;
	if (not GetIsValidBuiltParts())
	{
		return;
	}
	ShowTooltip();
	// A small tag at the cursor: the mode is on; the full plate waits for a structure.
	SetIdleLayout(true);
	SellCursorTooltipHelpers::SetTextIfChanged(M_TitleText.Get(), SellModeTitle);
	M_TitleText->SetColorAndOpacity(FSlateColor(SellModeUIStyle::AccentColor));
	M_DetailText->SetVisibility(ESlateVisibility::Collapsed);
	SetRefundVisible(false);
	SetWarnings({});
	SetKeyHints({MakeHint(KeyRightMouse, ActionExit)});
}

void UW_SellCursorTooltip::SetIdleLayout(const bool bIdle) const
{
	using namespace SellCursorTooltipLayout;
	const ESlateVisibility FullPlateVisibility = bIdle ? ESlateVisibility::Collapsed
		                                             : ESlateVisibility::HitTestInvisible;
	M_NameText->SetVisibility(FullPlateVisibility);
	M_HintsGroove->SetVisibility(FullPlateVisibility);
	M_RootSize->SetMinDesiredWidth(bIdle ? IdleMinWidth : PanelMinWidth);
}

bool UW_SellCursorTooltip::GetIsValidBuiltParts() const
{
	if (IsValid(M_TitleText) && IsValid(M_NameText) && IsValid(M_RefundGroove) && IsValid(M_RefundText)
		&& IsValid(M_DetailText) && IsValid(M_WarningsBox) && IsValid(M_HintsBox) && IsValid(M_RootSize)
		&& IsValid(M_HintsGroove))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_TitleText / tooltip parts",
	                                                             "GetIsValidBuiltParts", this);
	return false;
}

void UW_SellCursorTooltip::ShowQuote(const FRTSSellQuote& Quote)
{
	using namespace SellCursorTooltipText;
	using namespace SellCursorTooltipHelpers;
	if (not GetIsValidBuiltParts())
	{
		return;
	}
	ShowTooltip();
	SetIdleLayout(false);
	const bool bSellable = Quote.GetIsSellable();
	SellCursorTooltipHelpers::SetTextIfChanged(M_TitleText.Get(), bSellable ? SellTitle : CannotSellTitle);
	M_TitleText->SetColorAndOpacity(FSlateColor(bSellable ? SellModeUIStyle::AccentColor
		                                            : SellModeUIStyle::WarningColor));
	SellCursorTooltipHelpers::SetTextIfChanged(M_NameText.Get(), Quote.DisplayName);
	M_NameText->SetColorAndOpacity(FSlateColor(SellModeUIStyle::TextColor));
	SetWarnings(SellModeUIStyle::MakeQuoteWarnings(Quote));
	if (not bSellable)
	{
		M_DetailText->SetVisibility(ESlateVisibility::Collapsed);
		SetRefundVisible(false);
		SetKeyHints({MakeHint(KeyRightMouse, ActionExit)});
		return;
	}
	const FString RefundRichText = SellModeUIStyle::MakeResourceAmountsRichText(
		RTSSellRules::GetGrantedResources(Quote), /*bAsLoss=*/ false);
	SellCursorTooltipHelpers::SetTextIfChanged(M_RefundText.Get(), FText::FromString(RefundRichText));
	SetRefundVisible(not RefundRichText.IsEmpty());
	if (Quote.GetNeedsConfirm())
	{
		// The confirm spells out the price share and what goes with it; the plate stays small over the building.
		M_DetailText->SetVisibility(ESlateVisibility::Collapsed);
		SetKeyHints({MakeHint(KeyLeftMouse, ActionSellConfirm), MakeHint(KeyRightMouse, ActionExit)});
		return;
	}
	SellCursorTooltipHelpers::SetTextIfChanged(M_DetailText.Get(), SellModeUIStyle::MakeQuoteDetail(Quote));
	M_DetailText->SetVisibility(ESlateVisibility::HitTestInvisible);
	SetKeyHints({MakeHint(KeyLeftMouse, ActionSell), MakeHint(KeyRightMouse, ActionExit)});
}

void UW_SellCursorTooltip::HideTooltip()
{
	bM_IsShown = false;
	SetVisibility(ESlateVisibility::Collapsed);
}

void UW_SellCursorTooltip::PositionAtCursor(const FVector2D& MouseViewportPixels)
{
	using namespace SellCursorTooltipLayout;
	const float ViewportScale = UWidgetLayoutLibrary::GetViewportScale(this);
	if (ViewportScale <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector2D Mouse = MouseViewportPixels / ViewportScale;
	const FVector2D PlateSize = GetDesiredSize();
	const FVector2D Viewport = GetViewportSlateSize();
	FVector2D TopLeft = Mouse + CursorOffset;
	if (TopLeft.X + PlateSize.X > Viewport.X - EdgeMargin)
	{
		TopLeft.X = Mouse.X - CursorOffset.X - PlateSize.X;
	}
	if (TopLeft.Y + PlateSize.Y > Viewport.Y - EdgeMargin)
	{
		TopLeft.Y = Mouse.Y - CursorOffset.Y - PlateSize.Y;
	}
	TopLeft.X = FMath::Max(EdgeMargin, TopLeft.X);
	TopLeft.Y = FMath::Max(EdgeMargin, TopLeft.Y);
	SetPositionInViewport(TopLeft.RoundToVector(), /*bRemoveDPIScale=*/ false);
}

void UW_SellCursorTooltip::ShowTooltip()
{
	if (not IsInViewport())
	{
		AddToViewport(SellCursorTooltipLayout::ViewportZOrder);
		SetAlignmentInViewport(FVector2D::ZeroVector);
	}
	if (bM_IsShown)
	{
		return;
	}
	bM_IsShown = true;
	M_FadeAlpha = 0.f;
	SetRenderOpacity(0.f);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UW_SellCursorTooltip::BuildWidgetTree()
{
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	UVerticalBox* const Content = BuildPlate();
	BuildHeader(*Content);
	BuildRefund(*Content);
	M_WarningsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SellWarnings"));
	Content->AddChildToVerticalBox(M_WarningsBox);
	M_HintsGroove = AddGroove(*Content);
	M_HintsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SellKeyHints"));
	Content->AddChildToVerticalBox(M_HintsBox);
}

UVerticalBox* UW_SellCursorTooltip::BuildPlate()
{
	using namespace SellCursorTooltipLayout;
	USizeBox* const Root = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SellTooltip"));
	Root->SetMinDesiredWidth(PanelMinWidth);
	Root->SetMaxDesiredWidth(PanelMaxWidth);
	WidgetTree->RootWidget = Root;
	M_RootSize = Root;

	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SellTooltipPlate"));
	Plate->SetBrush(SellModeUIStyle::MakePlateBrush(SellModeUIStyle::PanelPlatePath));
	Plate->SetPadding(FMargin(0.f));
	Root->AddChild(Plate);

	UOverlay* const PlateStack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	Plate->SetContent(PlateStack);
	UImage* const Wear = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Wear->SetBrush(SellModeUIStyle::MakeWearBrush());
	UOverlaySlot* const WearSlot = PlateStack->AddChildToOverlay(Wear);
	WearSlot->SetHorizontalAlignment(HAlign_Fill);
	WearSlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* const Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UOverlaySlot* const ContentSlot = PlateStack->AddChildToOverlay(Content);
	ContentSlot->SetPadding(PanelPadding);
	ContentSlot->SetHorizontalAlignment(HAlign_Fill);
	ContentSlot->SetVerticalAlignment(VAlign_Fill);
	return Content;
}

void UW_SellCursorTooltip::BuildHeader(UVerticalBox& Content)
{
	using namespace SellCursorTooltipLayout;
	using namespace SellModeUIStyle;
	M_TitleText = MakeText(*WidgetTree, TitleFontSize, BoldTypeface, AccentColor, TitleLetterSpacing);
	Content.AddChildToVerticalBox(M_TitleText);
	M_NameText = MakeText(*WidgetTree, NameFontSize, BoldTypeface, TextColor);
	M_NameText->SetAutoWrapText(true);
	M_NameText->SetWrapTextAt(WarningWrapAt);
	Content.AddChildToVerticalBox(M_NameText);
}

void UW_SellCursorTooltip::BuildRefund(UVerticalBox& Content)
{
	using namespace SellCursorTooltipLayout;
	using namespace SellModeUIStyle;
	M_RefundGroove = AddGroove(Content);
	M_RefundText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("SellRefund"));
	ConfigureResourceRichText(*M_RefundText);
	Content.AddChildToVerticalBox(M_RefundText);
	M_DetailText = MakeText(*WidgetTree, SmallFontSize, RegularTypeface, MutedTextColor);
	Content.AddChildToVerticalBox(M_DetailText)->SetPadding(DetailPadding);
}

UImage* UW_SellCursorTooltip::AddGroove(UVerticalBox& Content)
{
	using namespace SellCursorTooltipLayout;
	UImage* const Groove = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Groove->SetBrush(SellModeUIStyle::MakeSolidBrush(GrooveSize));
	Groove->SetColorAndOpacity(SellModeUIStyle::GrooveColor);
	UVerticalBoxSlot* const GrooveSlot = Content.AddChildToVerticalBox(Groove);
	GrooveSlot->SetHorizontalAlignment(HAlign_Fill);
	GrooveSlot->SetPadding(GroovePadding);
	return Groove;
}

void UW_SellCursorTooltip::SetRefundVisible(const bool bVisible) const
{
	const ESlateVisibility RefundVisibility = bVisible ? ESlateVisibility::HitTestInvisible
		                                          : ESlateVisibility::Collapsed;
	M_RefundGroove->SetVisibility(RefundVisibility);
	M_RefundText->SetVisibility(RefundVisibility);
}

void UW_SellCursorTooltip::SetWarnings(const TArray<FText>& Warnings)
{
	using namespace SellCursorTooltipLayout;
	FString Signature;
	for (const FText& Warning : Warnings)
	{
		Signature += Warning.ToString() + TEXT("|");
	}
	if (Signature == M_WarningsSignature && M_WarningsBox->GetChildrenCount() == Warnings.Num())
	{
		return;
	}
	M_WarningsSignature = Signature;
	M_WarningsBox->ClearChildren();
	for (const FText& Warning : Warnings)
	{
		UTextBlock* const Line = SellModeUIStyle::MakeText(*WidgetTree, SmallFontSize, SellModeUIStyle::RegularTypeface,
		                                                   SellModeUIStyle::WarningColor);
		Line->SetText(Warning);
		Line->SetAutoWrapText(true);
		Line->SetWrapTextAt(WarningWrapAt);
		M_WarningsBox->AddChildToVerticalBox(Line)->SetPadding(WarningPadding);
	}
}

void UW_SellCursorTooltip::SetKeyHints(const TArray<FSellTooltipKeyHint>& KeyHints)
{
	using namespace SellCursorTooltipLayout;
	FString Signature;
	for (const FSellTooltipKeyHint& KeyHint : KeyHints)
	{
		for (const FText& Key : KeyHint.Keys)
		{
			Signature += Key.ToString() + TEXT("+");
		}
		Signature += KeyHint.Action.ToString() + TEXT("|");
	}
	if (Signature == M_HintsSignature)
	{
		return;
	}
	M_HintsSignature = Signature;
	M_HintsBox->ClearChildren();
	UHorizontalBox* HintRow = nullptr;
	for (int32 HintIndex = 0; HintIndex < KeyHints.Num(); ++HintIndex)
	{
		const bool bStartsRow = HintIndex % HintsPerRow == 0;
		if (bStartsRow)
		{
			HintRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			M_HintsBox->AddChildToVerticalBox(HintRow)->SetPadding(HintRowPadding);
		}
		UHorizontalBoxSlot* const HintSlot = HintRow->AddChildToHorizontalBox(MakeKeyHint(KeyHints[HintIndex]));
		HintSlot->SetPadding(FMargin(bStartsRow ? 0.f : HintGap, 0.f, 0.f, 0.f));
		HintSlot->SetVerticalAlignment(VAlign_Center);
	}
}

UHorizontalBox* UW_SellCursorTooltip::MakeKeyHint(const FSellTooltipKeyHint& KeyHint)
{
	using namespace SellCursorTooltipLayout;
	using namespace SellModeUIStyle;
	UHorizontalBox* const Hint = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	for (const FText& Key : KeyHint.Keys)
	{
		UHorizontalBoxSlot* const KeySlot = Hint->AddChildToHorizontalBox(MakeKeyCap(Key));
		KeySlot->SetPadding(KeyCapGap);
		KeySlot->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* const ActionText = MakeText(*WidgetTree, SmallFontSize, RegularTypeface, MutedTextColor);
	ActionText->SetText(KeyHint.Action);
	UHorizontalBoxSlot* const ActionSlot = Hint->AddChildToHorizontalBox(ActionText);
	ActionSlot->SetPadding(HintActionPadding);
	ActionSlot->SetVerticalAlignment(VAlign_Center);
	return Hint;
}

UBorder* UW_SellCursorTooltip::MakeKeyCap(const FText& KeyText)
{
	using namespace SellCursorTooltipLayout;
	using namespace SellModeUIStyle;
	UBorder* const KeyCap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	KeyCap->SetBrush(MakePlateBrush(KeyCapPlatePath));
	KeyCap->SetPadding(KeyCapPadding);
	KeyCap->SetHorizontalAlignment(HAlign_Center);
	KeyCap->SetVerticalAlignment(VAlign_Center);
	USizeBox* const KeyWidth = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	KeyWidth->SetMinDesiredWidth(KeyCapMinWidth - KeyCapPadding.Left - KeyCapPadding.Right);
	KeyCap->SetContent(KeyWidth);
	UTextBlock* const KeyLabel = MakeText(*WidgetTree, KeyCapFontSize, BoldTypeface, TextColor);
	KeyLabel->SetText(KeyText);
	KeyLabel->SetJustification(ETextJustify::Center);
	KeyWidth->AddChild(KeyLabel);
	return KeyCap;
}

FVector2D UW_SellCursorTooltip::GetViewportSlateSize() const
{
	const float ViewportScale = UWidgetLayoutLibrary::GetViewportScale(this);
	// GetViewportSize only reads the world from its context object; it just isn't declared const.
	const FVector2D ViewportPixels = UWidgetLayoutLibrary::GetViewportSize(const_cast<UW_SellCursorTooltip*>(this));
	return ViewportScale > KINDA_SMALL_NUMBER ? ViewportPixels / ViewportScale : ViewportPixels;
}
