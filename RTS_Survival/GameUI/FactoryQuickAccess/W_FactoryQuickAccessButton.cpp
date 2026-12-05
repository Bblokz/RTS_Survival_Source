// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_FactoryQuickAccessButton.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace FactoryQuickAccessButtonConstants
{
	// The training menu's quick navigation buttons darken the same plate art with this colour.
	const FLinearColor ButtonBackgroundColor(0.12f, 0.12f, 0.12f, 0.85f);
	// Gold of the training menu's "shown building" button, so the panel reads as part of the training menu.
	const FLinearColor AccentColor(0.75f, 0.55f, 0.15f, 1.0f);
	// sRGB #08090A: the dark groove of the mission objective plates.
	const FLinearColor GrooveColor(0.0024f, 0.0027f, 0.003f, 0.9f);
	// Cream text of the survival / placement panels (sRGB #ECE8DC).
	const FLinearColor TextColor = FLinearColor::FromSRGBColor(FColor(0xEC, 0xE8, 0xDC));
	const FLinearColor TextShadowColor(0.f, 0.f, 0.f, 0.85f);
	const FVector2D TextShadowOffset(1.f, 1.f);

	const FMargin IconPadding(5.f, 4.f, 5.f, 6.f);
	constexpr int32 FallbackFontSize = 9;
	constexpr int32 CountFontSize = 10;
	const FMargin CountPadding(0.f, 0.f, 3.f, 3.f);
	constexpr float ProgressBarHeight = 3.f;
	const FMargin ProgressBarPadding(4.f, 0.f, 4.f, 3.f);
	// One word names such as HQ read better in full than as one letter.
	constexpr int32 MaxLettersOfSingleWordName = 3;

	constexpr float AppearDurationSeconds = 0.24f;
	constexpr float AppearStartScale = 0.55f;
	constexpr float HoverRiseSpeed = 12.f;
	constexpr float HoverScaleIncrease = 0.07f;
	constexpr float FlashDurationSeconds = 1.1f;
	constexpr float FlashPulseCount = 2.f;
	constexpr float FlashMaxOpacity = 0.55f;
	constexpr float IdleTolerance = 0.001f;
}

namespace FactoryQuickAccessButtonEasing
{
	// Overshoots a little before settling, so the button pops instead of sliding into size.
	float EaseOutBack(const float Alpha)
	{
		constexpr float Overshoot = 1.70158f;
		const float Shifted = Alpha - 1.f;
		return 1.f + (Overshoot + 1.f) * Shifted * Shifted * Shifted + Overshoot * Shifted * Shifted;
	}
}

void UW_FactoryQuickAccessButton::InitFactoryButton(UTrainingMenuManager* TrainingMenuManager,
                                                    const ENomadicSubtype Building, const FSlateBrush* IconBrush,
                                                    const FButtonStyle& ButtonStyle, const float ButtonSize)
{
	M_TrainingMenuManager = TrainingMenuManager;
	M_Building = Building;
	BuildWidgetTree(IconBrush, ButtonStyle, ButtonSize);
	UpdateBuildingState(0, false, 0.f);
}

void UW_FactoryQuickAccessButton::BuildWidgetTree(const FSlateBrush* IconBrush, const FButtonStyle& ButtonStyle,
                                                  const float ButtonSize)
{
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	USizeBox* const SizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	SizeBox->SetWidthOverride(ButtonSize);
	SizeBox->SetHeightOverride(ButtonSize);
	WidgetTree->RootWidget = SizeBox;

	UOverlay* const Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	SizeBox->SetContent(Overlay);

	M_Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	M_Button->SetStyle(ButtonStyle);
	M_Button->SetBackgroundColor(FactoryQuickAccessButtonConstants::ButtonBackgroundColor);
	M_Button->OnClicked.AddDynamic(this, &UW_FactoryQuickAccessButton::OnButtonClicked);
	UOverlaySlot* const ButtonSlot = Overlay->AddChildToOverlay(M_Button);
	ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
	ButtonSlot->SetVerticalAlignment(VAlign_Fill);

	BuildIcon(*Overlay, IconBrush);
	BuildTrainingProgressBar(*Overlay);
	BuildCountText(*Overlay);
	BuildFlashImage(*Overlay);
}

void UW_FactoryQuickAccessButton::BuildIcon(UOverlay& Overlay, const FSlateBrush* IconBrush)
{
	const FString BuildingDisplayName = Global_GetNomadicDisplayName(M_Building);
	if (IconBrush)
	{
		UImage* const Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Icon->SetBrush(*IconBrush);
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		UOverlaySlot* const IconSlot = Overlay.AddChildToOverlay(Icon);
		IconSlot->SetHorizontalAlignment(HAlign_Fill);
		IconSlot->SetVerticalAlignment(VAlign_Fill);
		IconSlot->SetPadding(FactoryQuickAccessButtonConstants::IconPadding);
		return;
	}
	// A building without an icon shows its initials, so its button is never an empty square.
	UTextBlock* const InitialsText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	InitialsText->SetText(FText::FromString(GetBuildingInitials(BuildingDisplayName)));
	InitialsText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", FactoryQuickAccessButtonConstants::FallbackFontSize));
	InitialsText->SetColorAndOpacity(FSlateColor(FactoryQuickAccessButtonConstants::TextColor));
	InitialsText->SetVisibility(ESlateVisibility::HitTestInvisible);
	UOverlaySlot* const InitialsSlot = Overlay.AddChildToOverlay(InitialsText);
	InitialsSlot->SetHorizontalAlignment(HAlign_Center);
	InitialsSlot->SetVerticalAlignment(VAlign_Center);
}

void UW_FactoryQuickAccessButton::BuildTrainingProgressBar(UOverlay& Overlay)
{
	using namespace FactoryQuickAccessButtonConstants;
	FSlateBrush GrooveBrush;
	GrooveBrush.TintColor = FSlateColor(GrooveColor);
	FSlateBrush FillBrush;
	FillBrush.TintColor = FSlateColor(FLinearColor::White);
	FProgressBarStyle ProgressBarStyle;
	ProgressBarStyle.SetBackgroundImage(GrooveBrush);
	ProgressBarStyle.SetFillImage(FillBrush);
	ProgressBarStyle.SetMarqueeImage(FillBrush);

	M_TrainingProgressBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass());
	M_TrainingProgressBar->SetWidgetStyle(ProgressBarStyle);
	M_TrainingProgressBar->SetFillColorAndOpacity(AccentColor);
	M_TrainingProgressBar->SetVisibility(ESlateVisibility::Collapsed);

	USizeBox* const ProgressBarBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ProgressBarBox->SetHeightOverride(ProgressBarHeight);
	ProgressBarBox->SetContent(M_TrainingProgressBar);
	ProgressBarBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	UOverlaySlot* const ProgressSlot = Overlay.AddChildToOverlay(ProgressBarBox);
	ProgressSlot->SetHorizontalAlignment(HAlign_Fill);
	ProgressSlot->SetVerticalAlignment(VAlign_Bottom);
	ProgressSlot->SetPadding(ProgressBarPadding);
}

void UW_FactoryQuickAccessButton::BuildCountText(UOverlay& Overlay)
{
	using namespace FactoryQuickAccessButtonConstants;
	M_CountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_CountText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", CountFontSize));
	M_CountText->SetColorAndOpacity(FSlateColor(TextColor));
	M_CountText->SetShadowOffset(TextShadowOffset);
	M_CountText->SetShadowColorAndOpacity(TextShadowColor);
	M_CountText->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* const CountSlot = Overlay.AddChildToOverlay(M_CountText);
	CountSlot->SetHorizontalAlignment(HAlign_Right);
	CountSlot->SetVerticalAlignment(VAlign_Bottom);
	CountSlot->SetPadding(CountPadding);
}

void UW_FactoryQuickAccessButton::BuildFlashImage(UOverlay& Overlay)
{
	M_FlashImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	M_FlashImage->SetColorAndOpacity(FactoryQuickAccessButtonConstants::AccentColor);
	M_FlashImage->SetRenderOpacity(0.f);
	M_FlashImage->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* const FlashSlot = Overlay.AddChildToOverlay(M_FlashImage);
	FlashSlot->SetHorizontalAlignment(HAlign_Fill);
	FlashSlot->SetVerticalAlignment(VAlign_Fill);
}

void UW_FactoryQuickAccessButton::UpdateBuildingState(const int32 BuildingCount, const bool bIsTraining,
                                                      const float TrainingProgress)
{
	M_BuildingCount = BuildingCount;
	SetVisibility(BuildingCount > 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	UpdateTooltip();
	if (not GetIsValidCountText() || not GetIsValidTrainingProgressBar())
	{
		return;
	}
	// One building needs no number; from two on the badge says how many there are.
	constexpr int32 MinBuildingsForCount = 2;
	M_CountText->SetText(FText::AsNumber(BuildingCount));
	M_CountText->SetVisibility(BuildingCount >= MinBuildingsForCount
		                           ? ESlateVisibility::HitTestInvisible
		                           : ESlateVisibility::Collapsed);
	M_TrainingProgressBar->SetPercent(FMath::Clamp(TrainingProgress, 0.f, 1.f));
	M_TrainingProgressBar->SetVisibility(bIsTraining
		                                     ? ESlateVisibility::HitTestInvisible
		                                     : ESlateVisibility::Collapsed);
}

void UW_FactoryQuickAccessButton::UpdateTooltip()
{
	// Setting a tooltip builds a new one, which would restart an open tooltip on every refresh.
	if (M_TooltipBuildingCount == M_BuildingCount)
	{
		return;
	}
	M_TooltipBuildingCount = M_BuildingCount;
	FString Tooltip = Global_GetNomadicDisplayName(M_Building);
	if (M_BuildingCount > 1)
	{
		Tooltip += FString::Printf(TEXT(" (%d)"), M_BuildingCount);
	}
	Tooltip += TEXT("\nClick: open its training menu\nRight-click: show it on the map");
	SetToolTipText(FText::FromString(Tooltip));
}

void UW_FactoryQuickAccessButton::PlayAppearAnimation(const float DelaySeconds, const bool bFlash)
{
	M_AnimationState.AppearDelayRemaining = FMath::Max(DelaySeconds, 0.f);
	M_AnimationState.AppearElapsed = 0.f;
	M_AnimationState.bIsAppearing = true;
	M_AnimationState.bHasIdleTransform = false;
	if (bFlash && GetIsValidFlashImage())
	{
		M_AnimationState.FlashElapsed = 0.f;
		M_AnimationState.bIsFlashing = true;
		M_FlashImage->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	// Hidden until its turn comes, so a staggered row does not show every button at full size first.
	ApplyAnimatedTransform(FactoryQuickAccessButtonConstants::AppearStartScale, 0.f);
}

void UW_FactoryQuickAccessButton::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	float AppearScale = 1.f;
	float AppearOpacity = 1.f;
	TickAppearAnimation(InDeltaTime, AppearScale, AppearOpacity);
	TickHoverAnimation(InDeltaTime);
	TickFlashAnimation(InDeltaTime);

	const bool bIsAnimating = M_AnimationState.bIsAppearing || M_AnimationState.bIsFlashing
		|| M_AnimationState.HoverAlpha > FactoryQuickAccessButtonConstants::IdleTolerance;
	if (bIsAnimating)
	{
		ApplyAnimatedTransform(AppearScale, AppearOpacity);
		M_AnimationState.bHasIdleTransform = false;
		return;
	}
	if (not M_AnimationState.bHasIdleTransform)
	{
		// Whole pixels at rest: no scale left on an idle button (Docs/UI/Skins/ShippingReadyUI.md).
		SetRenderTransform(FWidgetTransform());
		SetRenderOpacity(1.f);
		M_AnimationState.bHasIdleTransform = true;
	}
}

void UW_FactoryQuickAccessButton::TickAppearAnimation(const float DeltaTime, float& OutScale, float& OutOpacity)
{
	using namespace FactoryQuickAccessButtonConstants;
	if (not M_AnimationState.bIsAppearing)
	{
		return;
	}
	if (M_AnimationState.AppearDelayRemaining > 0.f)
	{
		M_AnimationState.AppearDelayRemaining -= DeltaTime;
		OutScale = AppearStartScale;
		OutOpacity = 0.f;
		return;
	}
	M_AnimationState.AppearElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(M_AnimationState.AppearElapsed / AppearDurationSeconds, 0.f, 1.f);
	OutScale = FMath::Lerp(AppearStartScale, 1.f, FactoryQuickAccessButtonEasing::EaseOutBack(Alpha));
	OutOpacity = FMath::Clamp(Alpha * 2.f, 0.f, 1.f);
	M_AnimationState.bIsAppearing = Alpha < 1.f;
}

void UW_FactoryQuickAccessButton::TickHoverAnimation(const float DeltaTime)
{
	const float TargetHoverAlpha = M_AnimationState.bIsHovered ? 1.f : 0.f;
	M_AnimationState.HoverAlpha = FMath::FInterpTo(M_AnimationState.HoverAlpha, TargetHoverAlpha, DeltaTime,
	                                               FactoryQuickAccessButtonConstants::HoverRiseSpeed);
	if (not M_AnimationState.bIsHovered && M_AnimationState.HoverAlpha < FactoryQuickAccessButtonConstants::IdleTolerance)
	{
		M_AnimationState.HoverAlpha = 0.f;
	}
}

void UW_FactoryQuickAccessButton::TickFlashAnimation(const float DeltaTime)
{
	using namespace FactoryQuickAccessButtonConstants;
	if (not M_AnimationState.bIsFlashing || not GetIsValidFlashImage())
	{
		return;
	}
	// The flash waits for the pop so that it lights a button the player can already see.
	if (M_AnimationState.AppearDelayRemaining > 0.f)
	{
		return;
	}
	M_AnimationState.FlashElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(M_AnimationState.FlashElapsed / FlashDurationSeconds, 0.f, 1.f);
	// Pulses that fade out: |sin| gives FlashPulseCount bright moments, (1 - Alpha) lets them die away.
	const float Pulse = FMath::Abs(FMath::Sin(Alpha * PI * FlashPulseCount));
	M_FlashImage->SetRenderOpacity(Pulse * (1.f - Alpha) * FlashMaxOpacity);
	if (Alpha >= 1.f)
	{
		M_AnimationState.bIsFlashing = false;
		M_FlashImage->SetRenderOpacity(0.f);
		M_FlashImage->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UW_FactoryQuickAccessButton::ApplyAnimatedTransform(const float AppearScale, const float AppearOpacity)
{
	const float HoverScale = 1.f + M_AnimationState.HoverAlpha * FactoryQuickAccessButtonConstants::HoverScaleIncrease;
	FWidgetTransform Transform;
	Transform.Scale = FVector2D(AppearScale * HoverScale);
	SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	SetRenderTransform(Transform);
	SetRenderOpacity(AppearOpacity);
}

FReply UW_FactoryQuickAccessButton::NativeOnMouseButtonDown(const FGeometry& InGeometry,
                                                            const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() != EKeys::RightMouseButton)
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	FocusCameraOnNextBuilding();
	// Handled, so that the right click does not also reach the game as a move order.
	return FReply::Handled();
}

FReply UW_FactoryQuickAccessButton::NativeOnMouseButtonUp(const FGeometry& InGeometry,
                                                          const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

void UW_FactoryQuickAccessButton::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	M_AnimationState.bIsHovered = true;
}

void UW_FactoryQuickAccessButton::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	M_AnimationState.bIsHovered = false;
}

void UW_FactoryQuickAccessButton::OnButtonClicked()
{
	if (not GetIsValidTrainingMenuManager())
	{
		return;
	}
	// Selects the first building of this type; its training menu opens and this panel makes way for it.
	M_TrainingMenuManager->OnQuickNavButtonClicked(M_Building);
}

void UW_FactoryQuickAccessButton::FocusCameraOnNextBuilding()
{
	if (not GetIsValidTrainingMenuManager())
	{
		return;
	}
	const ACPPController* const PlayerController = Cast<ACPPController>(GetOwningPlayer());
	if (not IsValid(PlayerController))
	{
		return;
	}
	TArray<AActor*> Buildings;
	M_TrainingMenuManager->GetTrainingBuildingsOfPlayer(M_Building, Buildings);
	if (Buildings.IsEmpty())
	{
		return;
	}
	const int32 BuildingIndex = M_CameraCycleIndex % Buildings.Num();
	M_CameraCycleIndex = (BuildingIndex + 1) % Buildings.Num();
	PlayerController->FocusCameraOnActor(Buildings[BuildingIndex]);
}

FString UW_FactoryQuickAccessButton::GetBuildingInitials(const FString& BuildingDisplayName)
{
	TArray<FString> Words;
	BuildingDisplayName.ParseIntoArray(Words, TEXT(" "));
	if (Words.Num() <= 1)
	{
		return BuildingDisplayName.Left(FactoryQuickAccessButtonConstants::MaxLettersOfSingleWordName).ToUpper();
	}
	FString Initials;
	for (const FString& Word : Words)
	{
		Initials += Word.Left(1).ToUpper();
	}
	return Initials;
}

bool UW_FactoryQuickAccessButton::GetIsValidTrainingMenuManager() const
{
	if (M_TrainingMenuManager.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_TrainingMenuManager",
		"GetIsValidTrainingMenuManager",
		this
	);

	return false;
}

bool UW_FactoryQuickAccessButton::GetIsValidCountText() const
{
	if (IsValid(M_CountText))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_CountText",
		"GetIsValidCountText",
		this
	);

	return false;
}

bool UW_FactoryQuickAccessButton::GetIsValidTrainingProgressBar() const
{
	if (IsValid(M_TrainingProgressBar))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_TrainingProgressBar",
		"GetIsValidTrainingProgressBar",
		this
	);

	return false;
}

bool UW_FactoryQuickAccessButton::GetIsValidFlashImage() const
{
	if (IsValid(M_FlashImage))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_FlashImage",
		"GetIsValidFlashImage",
		this
	);

	return false;
}
