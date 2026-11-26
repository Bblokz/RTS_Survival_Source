// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_CommanderAbilityRow.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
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
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionButton.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionWidgetHelpers.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "W_CommanderSelectionMenu.h"

// Sized for the 404 unit wide worn row plates (T_CmdSel_AbilityRow_*) in the 480 wide kit panel (1920x1080 reference).
namespace CommanderAbilityRowLayout
{
	constexpr float IconWellSize = 72.f;
	constexpr float IconSize = 64.f;
	const FMargin IconWellPadding(4.f);
	// Inside the plate's edge and the 3 unit cream hover outline; the bottom keeps a strip for the PREVIEW lamp.
	const FMargin RowContentPadding(10.f, 12.f, 12.f, 22.f);
	const FMargin PreviewHintOffset(0.f, 0.f, 12.f, 5.f);
	const FMargin TextColumnPadding(12.f, 0.f, 0.f, 0.f);
	const FMargin DescriptionPadding(0.f, 4.f, 0.f, 0.f);
	const FVector2D TierTagSize(54.f, 24.f);
	// The tag's colour stripe takes its left 5 units; the numeral centres on the rest.
	const FMargin TierTagTextPadding(5.f, 0.f, 0.f, 1.f);
	const FMargin TierBadgeSlotPadding(8.f, 0.f, 0.f, 0.f);
	const FVector2D PreviewLampSize(18.f, 18.f);
	const FMargin PreviewLampPadding(0.f, 0.f, 2.f, 0.f);
	// "MARDER AND SCAVENGER DROP" fits one line beside the tier tag at this size.
	constexpr int32 TitleFontSize = 15;
	constexpr int32 TitleLetterSpacing = 10;
	constexpr int32 DescriptionFontSize = 13;
	constexpr int32 TierFontSize = 14;
	constexpr int32 TierLetterSpacing = 60;
	constexpr int32 MissingIconFontSize = 34;
	constexpr int32 PreviewHintFontSize = 10;
	constexpr int32 PreviewHintLetterSpacing = 200;
	// Only a hovered row shows the lamp, as in the mockup; the panel header already says CLICK TO PREVIEW.
	constexpr float PreviewHintIdleOpacity = 0.f;
	constexpr float HoverInSeconds = 0.10f;
	constexpr float HoverOutSeconds = 0.20f;
	constexpr float MinOpacityChange = 0.002f;
}

void UW_CommanderAbilityRow::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
}

void UW_CommanderAbilityRow::BuildWidgetTree()
{
	using namespace CommanderAbilityRowLayout;
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	// Never takes keyboard focus, so the menu keeps the arrow keys for the commander list. Its plate style is set in
	// SetupRow, once the menu hands over the look.
	M_RowButton = WidgetTree->ConstructWidget<UUnitVariantSelectionButton>(UUnitVariantSelectionButton::StaticClass());
	M_RowButton->OnClicked.AddDynamic(this, &UW_CommanderAbilityRow::OnRowClicked);
	WidgetTree->RootWidget = M_RowButton;

	UOverlay* const RowOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	if (UButtonSlot* const ContentSlot = Cast<UButtonSlot>(M_RowButton->SetContent(RowOverlay)))
	{
		ContentSlot->SetPadding(FMargin(0.f));
		ContentSlot->SetHorizontalAlignment(HAlign_Fill);
		ContentSlot->SetVerticalAlignment(VAlign_Fill);
	}
	UHorizontalBox* const RowBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	// Not HitTestInvisible: the tier tag must take the hover for its tooltip.
	RowBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UOverlaySlot* const RowSlot = RowOverlay->AddChildToOverlay(RowBox);
	RowSlot->SetHorizontalAlignment(HAlign_Fill);
	RowSlot->SetVerticalAlignment(VAlign_Fill);
	RowSlot->SetPadding(RowContentPadding);
	BuildIconWell(RowBox);
	BuildTexts(RowBox);
	UOverlaySlot* const HintSlot = RowOverlay->AddChildToOverlay(BuildPreviewHint());
	HintSlot->SetHorizontalAlignment(HAlign_Right);
	HintSlot->SetVerticalAlignment(VAlign_Bottom);
	HintSlot->SetPadding(PreviewHintOffset);
}

void UW_CommanderAbilityRow::BuildIconWell(UHorizontalBox* RowBox)
{
	using namespace CommanderAbilityRowLayout;
	USizeBox* const WellBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	WellBox->SetWidthOverride(IconWellSize);
	WellBox->SetHeightOverride(IconWellSize);
	WellBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	UHorizontalBoxSlot* const WellSlot = RowBox->AddChildToHorizontalBox(WellBox);
	WellSlot->SetVerticalAlignment(VAlign_Top);

	M_IconWell = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	M_IconWell->SetPadding(IconWellPadding);
	M_IconWell->SetHorizontalAlignment(HAlign_Center);
	M_IconWell->SetVerticalAlignment(VAlign_Center);
	WellBox->SetContent(M_IconWell);
	UOverlay* const WellOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	M_IconWell->SetContent(WellOverlay);
	M_Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	WellOverlay->AddChildToOverlay(M_Icon);
	M_MissingIconText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_MissingIconText->SetText(NSLOCTEXT("CommanderSelection", "MissingIcon", "?"));
	UOverlaySlot* const MissingSlot = WellOverlay->AddChildToOverlay(M_MissingIconText);
	MissingSlot->SetHorizontalAlignment(HAlign_Center);
	MissingSlot->SetVerticalAlignment(VAlign_Center);
}

void UW_CommanderAbilityRow::BuildTexts(UHorizontalBox* RowBox)
{
	using namespace CommanderAbilityRowLayout;
	UVerticalBox* const TextColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	TextColumn->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UHorizontalBoxSlot* const ColumnSlot = RowBox->AddChildToHorizontalBox(TextColumn);
	ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ColumnSlot->SetPadding(TextColumnPadding);

	UHorizontalBox* const TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	TitleRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	TextColumn->AddChildToVerticalBox(TitleRow);
	M_TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_TitleText->SetAutoWrapText(true);
	M_TitleText->SetVisibility(ESlateVisibility::HitTestInvisible);
	UHorizontalBoxSlot* const TitleSlot = TitleRow->AddChildToHorizontalBox(M_TitleText);
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TitleSlot->SetVerticalAlignment(VAlign_Top);

	UHorizontalBoxSlot* const BadgeSlot = TitleRow->AddChildToHorizontalBox(BuildTierBadge());
	BadgeSlot->SetVerticalAlignment(VAlign_Top);
	BadgeSlot->SetPadding(TierBadgeSlotPadding);

	M_DescriptionText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass());
	M_DescriptionText->SetAutoWrapText(true);
	TextColumn->AddChildToVerticalBox(M_DescriptionText)->SetPadding(DescriptionPadding);
}

UWidget* UW_CommanderAbilityRow::BuildTierBadge()
{
	using namespace CommanderAbilityRowLayout;
	USizeBox* const BadgeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	BadgeBox->SetWidthOverride(TierTagSize.X);
	BadgeBox->SetHeightOverride(TierTagSize.Y);
	BadgeBox->SetVisibility(ESlateVisibility::Visible);
	BadgeBox->SetToolTipText(NSLOCTEXT("CommanderSelection", "TierTooltip",
	                                   "Each operation sets the highest tier you may call in; abilities above it stay "
	                                   "locked until a later operation."));
	M_TierBadge = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	M_TierBadge->SetPadding(TierTagTextPadding);
	M_TierBadge->SetHorizontalAlignment(HAlign_Center);
	M_TierBadge->SetVerticalAlignment(VAlign_Center);
	BadgeBox->SetContent(M_TierBadge);
	M_TierText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_TierBadge->SetContent(M_TierText);
	return BadgeBox;
}

UWidget* UW_CommanderAbilityRow::BuildPreviewHint()
{
	using namespace CommanderAbilityRowLayout;
	M_PreviewHint = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	M_PreviewHint->SetVisibility(ESlateVisibility::HitTestInvisible);
	M_PreviewLamp = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	M_PreviewLamp->SetDesiredSizeOverride(PreviewLampSize);
	UHorizontalBoxSlot* const LampSlot = M_PreviewHint->AddChildToHorizontalBox(M_PreviewLamp);
	LampSlot->SetVerticalAlignment(VAlign_Center);
	LampSlot->SetPadding(PreviewLampPadding);
	M_PreviewHintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_PreviewHintText->SetText(NSLOCTEXT("CommanderSelection", "PreviewHint", "PREVIEW"));
	M_PreviewHint->AddChildToHorizontalBox(M_PreviewHintText)->SetVerticalAlignment(VAlign_Center);
	return M_PreviewHint;
}

void UW_CommanderAbilityRow::SetupRow(UW_CommanderSelectionMenu* Menu, const int32 SlotIndex,
                                      const FUnitVariantSelectionStyle& Style, const FCommanderSelectionLook& Look,
                                      UDataTable* RichTextStyle, const FCommanderSelectionAbilitySlot& AbilitySlot)
{
	M_Menu = Menu;
	M_SlotIndex = SlotIndex;
	bM_CanPreview = AbilitySlot.bHasTemplate;
	if (not GetIsValidDescriptionText())
	{
		return;
	}
	M_RowButton->SetStyle(Look.GetAbilityRowStyle(SlotIndex, bM_CanPreview));
	M_IconWell->SetBrush(Style.UnitIconWell);
	ApplyIcon(AbilitySlot);
	ApplyTexts(Style, RichTextStyle, AbilitySlot);
	ApplyTierBadge(Style, Look, AbilitySlot);
	ApplyPreviewHint(Style, Look);
	// Rows without a preview explain why the click does nothing; previewable rows say it with the lit PREVIEW lamp,
	// a tooltip would cover the description the player is reading.
	if (not bM_CanPreview)
	{
		M_RowButton->SetToolTipText(NSLOCTEXT("CommanderSelection", "NoPreviewTooltip",
		                                      "This ability has no preview yet."));
	}
}

void UW_CommanderAbilityRow::ApplyIcon(const FCommanderSelectionAbilitySlot& AbilitySlot)
{
	using namespace CommanderAbilityRowLayout;
	const bool bHasIcon = IsValid(AbilitySlot.Icon);
	if (bHasIcon)
	{
		// SetBrushFromTexture keeps the default 32 unit image size; the icons are drawn for the 64 unit well.
		FSlateBrush IconBrush;
		IconBrush.SetResourceObject(AbilitySlot.Icon);
		IconBrush.ImageSize = FVector2D(IconSize, IconSize);
		M_Icon->SetBrush(IconBrush);
	}
	// An empty brush would draw Slate's default white box.
	M_Icon->SetVisibility(bHasIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	M_MissingIconText->SetVisibility(bHasIcon ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UW_CommanderAbilityRow::ApplyTexts(const FUnitVariantSelectionStyle& Style, UDataTable* RichTextStyle,
                                        const FCommanderSelectionAbilitySlot& AbilitySlot)
{
	using namespace CommanderAbilityRowLayout;
	using namespace UnitVariantSelectionWidgets;
	ApplyTextOnMetal(M_MissingIconText, MakeFont(Style.HeadingFont, MissingIconFontSize), Style.MutedTextColor);
	ApplyTextOnMetal(M_TitleText, MakeFont(Style.HeadingFont, TitleFontSize, TitleLetterSpacing),
	                 AbilitySlot.bHasTemplate
		                 ? FSlateColor(CommanderSelectionColors::AbilityTitle)
		                 : Style.MutedTextColor);
	M_TitleText->SetText(AbilitySlot.Title.ToUpper());
	if (IsValid(RichTextStyle))
	{
		M_DescriptionText->SetTextStyleSet(RichTextStyle);
	}
	// Untagged text takes the screen's body font: the style set's monospace default made a kit overflow the panel.
	M_DescriptionText->SetDefaultFont(MakeFont(Style.BodyFont, DescriptionFontSize));
	M_DescriptionText->SetDefaultColorAndOpacity(FSlateColor(CommanderSelectionColors::AbilityDescription));
	M_DescriptionText->SetDefaultShadowOffset(TextShadowOffset);
	M_DescriptionText->SetDefaultShadowColorAndOpacity(TextShadowColor);
	M_DescriptionText->SetText(AbilitySlot.Description);
	M_DescriptionText->SetVisibility(AbilitySlot.Description.IsEmpty()
		                                 ? ESlateVisibility::Collapsed
		                                 : ESlateVisibility::HitTestInvisible);
}

void UW_CommanderAbilityRow::ApplyTierBadge(const FUnitVariantSelectionStyle& Style,
                                            const FCommanderSelectionLook& Look,
                                            const FCommanderSelectionAbilitySlot& AbilitySlot)
{
	using namespace CommanderAbilityRowLayout;
	const FText TierNumeral = AbilitySlot.bHasTemplate
		                          ? CommanderSelectionData::GetTierNumeral(AbilitySlot.Tier)
		                          : NSLOCTEXT("CommanderSelection", "TierPending", "?");
	M_TierText->SetText(TierNumeral);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		M_TierText, UnitVariantSelectionWidgets::MakeFont(Style.HeadingFont, TierFontSize, TierLetterSpacing),
		FSlateColor(CommanderSelectionColors::TierNumeral));
	M_TierBadge->SetBrush(Look.GetTierTag(AbilitySlot.Tier, AbilitySlot.bHasTemplate));
}

void UW_CommanderAbilityRow::ApplyPreviewHint(const FUnitVariantSelectionStyle& Style,
                                              const FCommanderSelectionLook& Look)
{
	using namespace CommanderAbilityRowLayout;
	M_PreviewLamp->SetBrush(Look.Lamp);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		M_PreviewHintText, UnitVariantSelectionWidgets::MakeFont(Style.HeadingFont, PreviewHintFontSize,
		                                                         PreviewHintLetterSpacing),
		FSlateColor(CommanderSelectionColors::Cream));
	M_PreviewHint->SetVisibility(bM_CanPreview ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	M_PreviewHint->SetRenderOpacity(PreviewHintIdleOpacity);
	M_SentHintOpacity = PreviewHintIdleOpacity;
}

bool UW_CommanderAbilityRow::GetHasWornPlate() const
{
	return IsValid(M_RowButton) && IsValid(M_RowButton->GetStyle().Normal.GetResourceObject());
}

void UW_CommanderAbilityRow::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TickHover(InDeltaTime);
}

void UW_CommanderAbilityRow::TickHover(const float DeltaSeconds)
{
	using namespace CommanderAbilityRowLayout;
	if (not IsValid(M_RowButton) || not IsValid(M_PreviewHint))
	{
		return;
	}
	// The plate swaps to its lit state at once (button style); the lamp and label fade in after it.
	const bool bIsLit = bM_CanPreview && M_RowButton->IsHovered();
	const float FadeSeconds = bIsLit ? HoverInSeconds : HoverOutSeconds;
	M_HoverRamp = FMath::FInterpConstantTo(M_HoverRamp, bIsLit ? 1.f : 0.f, DeltaSeconds, 1.f / FadeSeconds);
	const float HintOpacity = FMath::Lerp(PreviewHintIdleOpacity, 1.f, FMath::SmoothStep(0.f, 1.f, M_HoverRamp));
	if (FMath::IsNearlyEqual(HintOpacity, M_SentHintOpacity, MinOpacityChange))
	{
		return;
	}
	M_PreviewHint->SetRenderOpacity(HintOpacity);
	M_SentHintOpacity = HintOpacity;
}

void UW_CommanderAbilityRow::OnRowClicked()
{
	if (not bM_CanPreview || not M_Menu.IsValid())
	{
		return;
	}
	M_Menu->HandleAbilityRowClicked(M_SlotIndex);
}

bool UW_CommanderAbilityRow::GetIsValidDescriptionText() const
{
	if (IsValid(M_DescriptionText))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_DescriptionText",
	                                                             "GetIsValidDescriptionText", this);
	return false;
}
