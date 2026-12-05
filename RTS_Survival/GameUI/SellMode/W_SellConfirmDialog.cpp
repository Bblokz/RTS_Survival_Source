// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_SellConfirmDialog.h"

#include "SellModeUIStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/RichTextBlock.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "HAL/PlatformTime.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Player/SellMode/RTSSellTypes.h"

namespace SellConfirmDialogLayout
{
	// Above the HUD, the placement panel (3) and the sell tooltip (4); below the camera tour skip prompt (8).
	constexpr int32 ViewportZOrder = 6;
	constexpr float FadeInSeconds = 0.12f;
	// Clicks and keys this soon after the open are the rest of the click that opened it (a double click).
	constexpr double InputGraceSeconds = 0.35;
	// The world stays visible (the game is not paused), only pushed back a little.
	const FLinearColor BackdropColor(0.f, 0.f, 0.f, 0.2f);
	// Slate units between the click and the plate's near edge; the plate opens right of the click, else left of it.
	constexpr float AnchorGap = 36.f;
	constexpr float EdgeMargin = 16.f;
	// Used before the first layout pass gives the plate its real height.
	constexpr float EstimatedPlateHeight = 220.f;

	constexpr float PanelWidth = 400.f;
	const FMargin PanelPadding(20.f, 14.f, 20.f, 16.f);
	constexpr float QuestionWrapAt = PanelWidth - 40.f;
	const FVector2D GrooveSize(1.f, 2.f);
	const FMargin GroovePadding(0.f, 10.f, 0.f, 10.f);
	const FMargin QuestionPadding(0.f, 4.f, 0.f, 0.f);
	const FMargin DetailPadding(0.f, 3.f, 0.f, 0.f);
	const FMargin WarningPadding(0.f, 4.f, 0.f, 0.f);
	constexpr float RefundLabelGap = 12.f;

	constexpr float ButtonMinWidth = 124.f;
	constexpr float ButtonHeight = 34.f;
	constexpr float ButtonGap = 10.f;
	const FMargin ButtonContentPadding(10.f, 0.f, 12.f, 0.f);
	const FMargin KeyCapPadding(5.f, 1.f, 5.f, 2.f);
	const FMargin KeyToLabelPadding(0.f, 0.f, 8.f, 0.f);
	// Brightness of the button plate when hovered and pressed, against its normal look.
	const FLinearColor HoveredTint(1.35f, 1.3f, 1.2f, 1.f);
	const FLinearColor PressedTint(0.75f, 0.75f, 0.75f, 1.f);

	constexpr int32 TitleFontSize = 11;
	constexpr int32 TitleLetterSpacing = 180;
	constexpr int32 QuestionFontSize = 17;
	constexpr int32 BodyFontSize = 12;
	constexpr int32 SmallFontSize = 11;
	constexpr int32 ButtonFontSize = 13;
	constexpr int32 KeyCapFontSize = 9;
}

namespace SellConfirmDialogText
{
	const FText Title = NSLOCTEXT("RTSSell", "ConfirmTitle", "SELL STRUCTURE");
	const FText RefundLabel = NSLOCTEXT("RTSSell", "ConfirmRefundLabel", "You get back");
	const FText SellLabel = NSLOCTEXT("RTSSell", "ConfirmSell", "Sell");
	const FText CancelLabel = NSLOCTEXT("RTSSell", "ConfirmCancel", "Cancel");
	const FText SellKey = NSLOCTEXT("RTSSell", "ConfirmSellKey", "ENTER");
	const FText CancelKey = NSLOCTEXT("RTSSell", "ConfirmCancelKey", "ESC");
}

void UW_SellConfirmDialog::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	BuildWidgetTree();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UW_SellConfirmDialog::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (not bM_IsOpen || M_FadeAlpha >= 1.f)
	{
		return;
	}
	M_FadeAlpha = FMath::Min(1.f, M_FadeAlpha + InDeltaTime / SellConfirmDialogLayout::FadeInSeconds);
	SetRenderOpacity(M_FadeAlpha);
}

void UW_SellConfirmDialog::OpenDialog(const FRTSSellQuote& Quote, const FVector2D& AnchorViewportPixels)
{
	if (not GetIsValidBuiltParts())
	{
		return;
	}
	if (not IsInViewport())
	{
		AddToViewport(SellConfirmDialogLayout::ViewportZOrder);
	}
	M_QuestionText->SetText(FText::Format(
		NSLOCTEXT("RTSSell", "ConfirmQuestion", "Are you sure you want to sell the {0}?"), Quote.DisplayName));
	RefreshQuote(Quote);
	PlacePlateBesideAnchor(AnchorViewportPixels);
	bM_IsOpen = true;
	M_OpenedAtRealSeconds = FPlatformTime::Seconds();
	M_FadeAlpha = 0.f;
	SetRenderOpacity(0.f);
	SetVisibility(ESlateVisibility::Visible);
	SetKeyboardFocus();
}

void UW_SellConfirmDialog::PlacePlateBesideAnchor(const FVector2D& AnchorViewportPixels)
{
	using namespace SellConfirmDialogLayout;
	const float ViewportScale = UWidgetLayoutLibrary::GetViewportScale(this);
	if (ViewportScale <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector2D Anchor = AnchorViewportPixels / ViewportScale;
	const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(this) / ViewportScale;
	M_Plate->ForceLayoutPrepass();
	const float PlateHeight = M_Plate->GetDesiredSize().Y > 0.f ? M_Plate->GetDesiredSize().Y : EstimatedPlateHeight;

	// Right of the click, or left of it near the right edge: either way the buttons never sit under the cursor.
	float Left = Anchor.X + AnchorGap;
	if (Left + PanelWidth > Viewport.X - EdgeMargin)
	{
		Left = Anchor.X - AnchorGap - PanelWidth;
	}
	const float MaxTop = FMath::Max(EdgeMargin, Viewport.Y - EdgeMargin - PlateHeight);
	const float Top = FMath::Clamp(Anchor.Y - PlateHeight * 0.5f, EdgeMargin, MaxTop);
	M_PlateSlot->SetPadding(FMargin(FMath::Max(EdgeMargin, Left), Top, 0.f, 0.f));
}

bool UW_SellConfirmDialog::GetIsValidBuiltParts() const
{
	if (IsValid(M_Plate) && IsValid(M_PlateSlot) && IsValid(M_QuestionText) && IsValid(M_RefundText)
		&& IsValid(M_DetailText) && IsValid(M_WarningsBox))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Plate / dialog texts",
	                                                             "GetIsValidBuiltParts", this);
	return false;
}

bool UW_SellConfirmDialog::GetIsPastInputGrace() const
{
	return FPlatformTime::Seconds() - M_OpenedAtRealSeconds >= SellConfirmDialogLayout::InputGraceSeconds;
}

void UW_SellConfirmDialog::RefreshQuote(const FRTSSellQuote& Quote)
{
	if (not GetIsValidBuiltParts())
	{
		return;
	}
	const FText RefundText = FText::FromString(SellModeUIStyle::MakeResourceAmountsRichText(
		RTSSellRules::GetGrantedResources(Quote), /*bAsLoss=*/ false));
	if (not M_RefundText->GetText().EqualTo(RefundText))
	{
		M_RefundText->SetText(RefundText);
	}
	const FText DetailText = SellModeUIStyle::MakeQuoteDetail(Quote);
	if (not M_DetailText->GetText().EqualTo(DetailText))
	{
		M_DetailText->SetText(DetailText);
	}
	SetWarnings(SellModeUIStyle::MakeQuoteWarnings(Quote));
}

void UW_SellConfirmDialog::CloseDialog()
{
	if (not bM_IsOpen)
	{
		return;
	}
	bM_IsOpen = false;
	SetVisibility(ESlateVisibility::Collapsed);
	if (FSlateApplication::IsInitialized())
	{
		// Hand the keys back to the game (camera keys, hotkeys) now that nothing here needs them.
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

FReply UW_SellConfirmDialog::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Enter || Key == EKeys::Virtual_Accept)
	{
		if (not GetIsPastInputGrace())
		{
			return FReply::Handled();
		}
		Answer(true);
		return FReply::Handled();
	}
	if (Key == EKeys::Escape)
	{
		Answer(false);
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UW_SellConfirmDialog::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// The buttons take their own clicks; this sees clicks on the plate and on the dimmed screen around it.
	const bool bOnPlate = IsValid(M_Plate) && M_Plate->GetCachedGeometry().IsUnderLocation(
		InMouseEvent.GetScreenSpacePosition());
	const bool bRightClick = InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton;
	if (GetIsPastInputGrace() && (bRightClick || not bOnPlate))
	{
		Answer(false);
	}
	// Never let a click fall through to the world while the question is open.
	return FReply::Handled();
}

FReply UW_SellConfirmDialog::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry,
                                                            const FPointerEvent& InMouseEvent)
{
	// The second half of a double click on the structure: it answers nothing.
	return FReply::Handled();
}

void UW_SellConfirmDialog::BuildWidgetTree()
{
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	UOverlay* const Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("SellConfirm"));
	WidgetTree->RootWidget = Root;

	UImage* const Backdrop = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("SellConfirmBackdrop"));
	Backdrop->SetBrush(SellModeUIStyle::MakeSolidBrush(FVector2D(1.f, 1.f)));
	Backdrop->SetColorAndOpacity(SellConfirmDialogLayout::BackdropColor);
	UOverlaySlot* const BackdropSlot = Root->AddChildToOverlay(Backdrop);
	BackdropSlot->SetHorizontalAlignment(HAlign_Fill);
	BackdropSlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* const Content = BuildPlate(*Root);
	BuildBody(*Content);
	AddGroove(*Content);
	BuildButtons(*Content);
}

UVerticalBox* UW_SellConfirmDialog::BuildPlate(UOverlay& Root)
{
	using namespace SellConfirmDialogLayout;
	USizeBox* const PlateSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	PlateSize->SetWidthOverride(PanelWidth);
	M_PlateSlot = Root.AddChildToOverlay(PlateSize);
	M_PlateSlot->SetHorizontalAlignment(HAlign_Left);
	M_PlateSlot->SetVerticalAlignment(VAlign_Top);

	M_Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SellConfirmPlate"));
	M_Plate->SetBrush(SellModeUIStyle::MakePlateBrush(SellModeUIStyle::PanelPlatePath));
	M_Plate->SetPadding(FMargin(0.f));
	PlateSize->AddChild(M_Plate);

	UOverlay* const PlateStack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	M_Plate->SetContent(PlateStack);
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

void UW_SellConfirmDialog::BuildBody(UVerticalBox& Content)
{
	using namespace SellConfirmDialogLayout;
	using namespace SellModeUIStyle;
	UTextBlock* const TitleText = MakeText(*WidgetTree, TitleFontSize, BoldTypeface, AccentColor, TitleLetterSpacing);
	TitleText->SetText(SellConfirmDialogText::Title);
	Content.AddChildToVerticalBox(TitleText);

	M_QuestionText = MakeText(*WidgetTree, QuestionFontSize, BoldTypeface, TextColor);
	M_QuestionText->SetAutoWrapText(true);
	M_QuestionText->SetWrapTextAt(QuestionWrapAt);
	Content.AddChildToVerticalBox(M_QuestionText)->SetPadding(QuestionPadding);
	AddGroove(Content);

	UHorizontalBox* const RefundRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Content.AddChildToVerticalBox(RefundRow);
	UTextBlock* const RefundLabel = MakeText(*WidgetTree, BodyFontSize, RegularTypeface, MutedTextColor);
	RefundLabel->SetText(SellConfirmDialogText::RefundLabel);
	UHorizontalBoxSlot* const LabelSlot = RefundRow->AddChildToHorizontalBox(RefundLabel);
	LabelSlot->SetPadding(FMargin(0.f, 0.f, RefundLabelGap, 0.f));
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	M_RefundText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("SellConfirmRefund"));
	ConfigureResourceRichText(*M_RefundText);
	RefundRow->AddChildToHorizontalBox(M_RefundText)->SetVerticalAlignment(VAlign_Center);

	M_DetailText = MakeText(*WidgetTree, SmallFontSize, RegularTypeface, MutedTextColor);
	Content.AddChildToVerticalBox(M_DetailText)->SetPadding(DetailPadding);
	M_WarningsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SellConfirmWarnings"));
	Content.AddChildToVerticalBox(M_WarningsBox);
}

void UW_SellConfirmDialog::BuildButtons(UVerticalBox& Content)
{
	using namespace SellConfirmDialogLayout;
	using namespace SellConfirmDialogText;
	UHorizontalBox* const ButtonRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBoxSlot* const RowSlot = Content.AddChildToVerticalBox(ButtonRow);
	RowSlot->SetHorizontalAlignment(HAlign_Right);

	M_CancelButton = MakeDialogButton(CancelKey, CancelLabel, SellModeUIStyle::TextColor);
	M_CancelButton->OnClicked.AddDynamic(this, &UW_SellConfirmDialog::OnCancelClicked);
	ButtonRow->AddChildToHorizontalBox(M_CancelButton);

	M_SellButton = MakeDialogButton(SellKey, SellLabel, SellModeUIStyle::AccentColor);
	M_SellButton->OnClicked.AddDynamic(this, &UW_SellConfirmDialog::OnSellClicked);
	ButtonRow->AddChildToHorizontalBox(M_SellButton)->SetPadding(FMargin(ButtonGap, 0.f, 0.f, 0.f));
}

UButton* UW_SellConfirmDialog::MakeDialogButton(const FText& KeyText, const FText& Label,
                                               const FLinearColor& LabelColor)
{
	using namespace SellConfirmDialogLayout;
	using namespace SellModeUIStyle;
	UButton* const Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	FSlateBrush Normal = MakePlateBrush(KeyCapPlatePath);
	FSlateBrush Hovered = Normal;
	Hovered.TintColor = FSlateColor(HoveredTint);
	FSlateBrush Pressed = Normal;
	Pressed.TintColor = FSlateColor(PressedTint);
	FButtonStyle Style;
	Style.SetNormal(Normal);
	Style.SetHovered(Hovered);
	Style.SetPressed(Pressed);
	Style.SetDisabled(Normal);
	Style.SetNormalPadding(FMargin(0.f));
	Style.SetPressedPadding(FMargin(0.f, 1.f, 0.f, -1.f));
	Button->SetStyle(Style);

	USizeBox* const ButtonSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ButtonSize->SetMinDesiredWidth(ButtonMinWidth);
	ButtonSize->SetHeightOverride(ButtonHeight);
	Button->AddChild(ButtonSize);
	UHorizontalBox* const ButtonContent = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	ButtonSize->AddChild(ButtonContent);

	UBorder* const KeyCap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	KeyCap->SetBrush(MakePlateBrush(PanelPlatePath));
	KeyCap->SetPadding(KeyCapPadding);
	UTextBlock* const KeyLabel = MakeText(*WidgetTree, KeyCapFontSize, BoldTypeface, MutedTextColor);
	KeyLabel->SetText(KeyText);
	KeyCap->SetContent(KeyLabel);
	UHorizontalBoxSlot* const KeySlot = ButtonContent->AddChildToHorizontalBox(KeyCap);
	KeySlot->SetPadding(FMargin(ButtonContentPadding.Left, 0.f, 0.f, 0.f) + KeyToLabelPadding);
	KeySlot->SetVerticalAlignment(VAlign_Center);

	UTextBlock* const LabelText = MakeText(*WidgetTree, ButtonFontSize, BoldTypeface, LabelColor);
	LabelText->SetText(Label);
	UHorizontalBoxSlot* const LabelSlot = ButtonContent->AddChildToHorizontalBox(LabelText);
	LabelSlot->SetPadding(FMargin(0.f, 0.f, ButtonContentPadding.Right, 0.f));
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	LabelSlot->SetHorizontalAlignment(HAlign_Center);
	LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	return Button;
}

void UW_SellConfirmDialog::AddGroove(UVerticalBox& Content)
{
	using namespace SellConfirmDialogLayout;
	UImage* const Groove = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Groove->SetBrush(SellModeUIStyle::MakeSolidBrush(GrooveSize));
	Groove->SetColorAndOpacity(SellModeUIStyle::GrooveColor);
	UVerticalBoxSlot* const GrooveSlot = Content.AddChildToVerticalBox(Groove);
	GrooveSlot->SetHorizontalAlignment(HAlign_Fill);
	GrooveSlot->SetPadding(GroovePadding);
}

void UW_SellConfirmDialog::SetWarnings(const TArray<FText>& Warnings)
{
	using namespace SellConfirmDialogLayout;
	FString Signature;
	for (const FText& Warning : Warnings)
	{
		Signature += Warning.ToString() + TEXT("|");
	}
	FString ShownSignature;
	for (UWidget* const Child : M_WarningsBox->GetAllChildren())
	{
		if (const UTextBlock* const Line = Cast<UTextBlock>(Child))
		{
			ShownSignature += Line->GetText().ToString() + TEXT("|");
		}
	}
	if (Signature == ShownSignature)
	{
		return;
	}
	M_WarningsBox->ClearChildren();
	for (const FText& Warning : Warnings)
	{
		UTextBlock* const Line = SellModeUIStyle::MakeText(*WidgetTree, SmallFontSize, SellModeUIStyle::RegularTypeface,
		                                                   SellModeUIStyle::WarningColor);
		Line->SetText(Warning);
		Line->SetAutoWrapText(true);
		Line->SetWrapTextAt(QuestionWrapAt);
		M_WarningsBox->AddChildToVerticalBox(Line)->SetPadding(WarningPadding);
	}
}

void UW_SellConfirmDialog::OnSellClicked()
{
	if (not GetIsPastInputGrace())
	{
		return;
	}
	Answer(true);
}

void UW_SellConfirmDialog::OnCancelClicked()
{
	if (not GetIsPastInputGrace())
	{
		return;
	}
	Answer(false);
}

void UW_SellConfirmDialog::Answer(const bool bConfirmed)
{
	if (not bM_IsOpen)
	{
		return;
	}
	CloseDialog();
	if (bConfirmed)
	{
		OnConfirmed.ExecuteIfBound();
		return;
	}
	OnCancelled.ExecuteIfBound();
}
