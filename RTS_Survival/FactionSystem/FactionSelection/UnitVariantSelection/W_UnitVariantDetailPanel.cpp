// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_UnitVariantDetailPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/RichTextBlock.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/GameUI/TacticalIcons/TacticalIconCatalog.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Slate/SlateBrushAsset.h"
#include "UnitVariantProbes.h"
#include "UnitVariantSelectionWidgetHelpers.h"
#include "UnitVariantStatComparison.h"
#include "UnitVariantWeaponWidgets.h"

namespace UnitVariantDetailPanelLayout
{
	// The variant panel's height; a longer list scrolls inside the plate.
	constexpr float PanelMaxHeight = 848.f;
	const FMargin PanelPadding(24.f, 20.f, 24.f, 24.f);
	const FMargin SectionLabelPadding(0.f, 18.f, 0.f, 8.f);
	// The first label sits at the glass pane's top padding.
	const FMargin FirstSectionLabelPadding(0.f, 0.f, 0.f, 8.f);
	// Glass pane: a gap under the variant name, then the sections inset from the pane's rim.
	const FMargin GlassSectionPadding(0.f, 10.f, 0.f, 0.f);
	const FMargin GlassPanePadding(10.f, 10.f, 10.f, 12.f);
	// The sheen runs along the top edge, inset so it stays inside the rounded rim.
	constexpr float GlassSheenHeight = 1.f;
	const FMargin GlassSheenPadding(4.f, 1.f, 4.f, 0.f);
	constexpr float RowSpacing = 12.f;
	const FVector2D AbilityIconSize(64.f, 64.f);
	const FVector2D WeaponIconSize(56.f, 56.f);
	// Small like the in-game description's badges, so the sections below stay in view.
	constexpr float TacticalBadgeSize = 40.f;
	const FMargin TacticalTextPadding(12.f, 0.f, 0.f, 0.f);
	constexpr float TacticalRowSpacing = 6.f;
	const FMargin IconWellPadding(4.f);
	const FMargin RowTextPadding(14.f, 0.f, 0.f, 0.f);
	const FMargin TitlePadding(0.f, 0.f, 0.f, 4.f);
	const FMargin ChangeTagPadding(8.f, 3.f, 0.f, 0.f);
	const FMargin ChangeArrowsPadding(10.f, 0.f, 0.f, 0.f);
	// A lost ability or weapon stays readable but clearly secondary to what the variant has.
	constexpr float RemovedRowOpacity = 0.45f;
	constexpr int32 LabelFontSize = 12;
	constexpr int32 LabelLetterSpacing = 100;
	constexpr int32 VariantNameFontSize = 20;
	constexpr int32 RowTitleFontSize = 16;
	constexpr int32 ChangeTagFontSize = 11;
	constexpr int32 BodyFontSize = 14;
	constexpr int32 CalibreFallbackFontSize = 14;
}

void UW_UnitVariantDetailPanel::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
}

void UW_UnitVariantDetailPanel::BuildWidgetTree()
{
	using namespace UnitVariantDetailPanelLayout;
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	USizeBox* const PanelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	PanelBox->SetWidthOverride(PanelWidth);
	PanelBox->SetMaxDesiredHeight(PanelMaxHeight);
	WidgetTree->RootWidget = PanelBox;
	M_Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	M_Plate->SetPadding(PanelPadding);
	PanelBox->SetContent(M_Plate);
	UScrollBox* const ScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	M_Plate->SetContent(ScrollBox);

	UVerticalBox* const PanelColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	ScrollBox->AddChild(PanelColumn);
	M_VariantNameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_VariantNameText->SetAutoWrapText(true);
	PanelColumn->AddChildToVerticalBox(M_VariantNameText);
	PanelColumn->AddChildToVerticalBox(BuildGlassSection())->SetPadding(GlassSectionPadding);
	// Never takes the mouse from the hangar or the cards it sits next to.
	SetVisibility(ESlateVisibility::Hidden);
}

UWidget* UW_UnitVariantDetailPanel::BuildGlassSection()
{
	using namespace UnitVariantDetailPanelLayout;
	M_GlassBlur = WidgetTree->ConstructWidget<UBackgroundBlur>(UBackgroundBlur::StaticClass());
	M_GlassBlur->SetPadding(FMargin(0.f));
	M_GlassBlur->SetHorizontalAlignment(HAlign_Fill);
	M_GlassBlur->SetVerticalAlignment(VAlign_Fill);
	UOverlay* const GlassOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	M_GlassBlur->SetContent(GlassOverlay);

	M_GlassPane = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	M_GlassPane->SetPadding(GlassPanePadding);
	UOverlaySlot* const PaneSlot = GlassOverlay->AddChildToOverlay(M_GlassPane);
	PaneSlot->SetHorizontalAlignment(HAlign_Fill);
	PaneSlot->SetVerticalAlignment(VAlign_Fill);
	M_SectionColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	M_GlassPane->SetContent(M_SectionColumn);

	USizeBox* const SheenBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	SheenBox->SetHeightOverride(GlassSheenHeight);
	// The default brush is a plain white quad; the style's tint makes it the sheen.
	M_GlassSheen = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	SheenBox->SetContent(M_GlassSheen);
	UOverlaySlot* const SheenSlot = GlassOverlay->AddChildToOverlay(SheenBox);
	SheenSlot->SetHorizontalAlignment(HAlign_Fill);
	SheenSlot->SetVerticalAlignment(VAlign_Top);
	SheenSlot->SetPadding(GlassSheenPadding);
	return M_GlassBlur;
}

void UW_UnitVariantDetailPanel::SetupPanel(const FUnitVariantSelectionStyle& Style, UDataTable* RichTextStyle,
                                           const UDataTable* WeaponCardTable,
                                           const UTacticalIconCatalog* TacticalIconCatalog)
{
	using namespace UnitVariantDetailPanelLayout;
	M_Style = Style;
	M_RichTextStyle = RichTextStyle;
	M_WeaponCardTable = WeaponCardTable;
	M_TacticalIconCatalog = TacticalIconCatalog;
	M_DamageStatIcon = Style.DamageStatIcon.LoadSynchronous();
	M_PenetrationStatIcon = Style.PenetrationStatIcon.LoadSynchronous();
	M_ReloadStatIcon = Style.ReloadStatIcon.LoadSynchronous();
	M_MagazineStatIcon = Style.MagazineStatIcon.LoadSynchronous();
	if (not GetIsValidPlate())
	{
		return;
	}
	// The card art is drawn to stretch, so it frames a panel of any height.
	M_Plate->SetBrush(Style.Card.Normal);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		M_VariantNameText, UnitVariantSelectionWidgets::MakeFont(Style.HeadingFont, VariantNameFontSize),
		Style.SelectedTextColor);
	M_GlassPane->SetBrush(Style.VariantSectionGlass);
	M_GlassSheen->SetColorAndOpacity(Style.VariantSectionSheenColor);
	M_GlassBlur->SetBlurStrength(Style.VariantSectionBlurStrength);
	// Low scalability turns the blur off; the tint alone then still marks the pane.
	M_GlassBlur->SetLowQualityFallbackBrush(FSlateNoResource());
}

void UW_UnitVariantDetailPanel::ShowVariant(const FUnitVariantDetailContent& Content)
{
	if (not GetIsValidPlate() || Content.AbilityCards == nullptr)
	{
		return;
	}
	M_VariantNameText->SetText(Content.VariantName.ToUpper());
	M_SectionColumn->ClearChildren();
	AddTacticalIconSection(Content);
	AddAbilitySection(Content);
	AddWeaponSection(Content);
	AddAddOnArmorSection(Content);
	AddComparisonSection(Content);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UW_UnitVariantDetailPanel::HidePanel()
{
	SetVisibility(ESlateVisibility::Hidden);
}

void UW_UnitVariantDetailPanel::AddTacticalIconSection(const FUnitVariantDetailContent& Content)
{
	using namespace UnitVariantDetailPanelLayout;
	if (not IsValid(M_TacticalIconCatalog))
	{
		return;
	}
	TArray<const FTacticalIconInfo*> Icons;
	M_TacticalIconCatalog->GetIconsForPortrait(Content.PortraitResource, Icons);
	if (Icons.IsEmpty())
	{
		return;
	}
	AddSectionLabel(NSLOCTEXT("UnitVariantSelection", "TacticalIconsLabel", "TACTICAL ICONS"));
	for (const FTacticalIconInfo* const IconInfo : Icons)
	{
		UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		USizeBox* const BadgeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		BadgeBox->SetWidthOverride(TacticalBadgeSize);
		BadgeBox->SetHeightOverride(TacticalBadgeSize);
		UImage* const Badge = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Badge->SetBrushFromTexture(IconInfo->BadgeTexture);
		BadgeBox->SetContent(Badge);
		Row->AddChildToHorizontalBox(BadgeBox)->SetVerticalAlignment(VAlign_Center);

		URichTextBlock* const DescriptionText = WidgetTree->ConstructWidget<URichTextBlock>(
			URichTextBlock::StaticClass());
		DescriptionText->SetTextStyleSet(M_RichTextStyle);
		DescriptionText->SetAutoWrapText(true);
		DescriptionText->SetText(FText::FromString(IconInfo->GetRichDescription()));
		UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(DescriptionText);
		TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TextSlot->SetVerticalAlignment(VAlign_Center);
		TextSlot->SetPadding(TacticalTextPadding);

		// Two short lines belong together; they keep a tighter gap than the ability and weapon rows.
		M_SectionColumn->AddChildToVerticalBox(Row)->SetPadding(
			FMargin(0.f, bM_NextRowFollowsLabel ? 0.f : TacticalRowSpacing, 0.f, 0.f));
		bM_NextRowFollowsLabel = false;
	}
}

void UW_UnitVariantDetailPanel::AddAbilitySection(const FUnitVariantDetailContent& Content)
{
	AddSectionLabel(NSLOCTEXT("UnitVariantSelection", "AbilitiesLabel", "ABILITIES"));
	const TArray<FUnitVariantAbilityCard>& AbilityCards = *Content.AbilityCards;
	const TArray<FUnitVariantAbilityCard> NoCards;
	const TArray<FUnitVariantAbilityCard>& BaseCards = Content.BaseAbilityCards != nullptr
		                                                   ? *Content.BaseAbilityCards
		                                                   : NoCards;
	for (const FUnitVariantAbilityCard& AbilityCard : AbilityCards)
	{
		const bool bIsGained = Content.BaseAbilityCards != nullptr && not BaseCards.ContainsByPredicate(
			[&AbilityCard](const FUnitVariantAbilityCard& BaseCard) { return BaseCard.GetIsSameAbility(AbilityCard); });
		AddAbilityRow(AbilityCard, bIsGained ? EUnitVariantChange::Gained : EUnitVariantChange::Unchanged);
	}
	int32 RemovedCount = 0;
	for (const FUnitVariantAbilityCard& BaseCard : BaseCards)
	{
		if (not AbilityCards.ContainsByPredicate(
			[&BaseCard](const FUnitVariantAbilityCard& AbilityCard) { return AbilityCard.GetIsSameAbility(BaseCard); }))
		{
			AddAbilityRow(BaseCard, EUnitVariantChange::Removed);
			++RemovedCount;
		}
	}
	if (AbilityCards.IsEmpty() && RemovedCount == 0)
	{
		AddMutedLine(NSLOCTEXT("UnitVariantSelection", "NoAbilities", "No special abilities."));
	}
}

void UW_UnitVariantDetailPanel::AddWeaponSection(const FUnitVariantDetailContent& Content)
{
	AddSectionLabel(NSLOCTEXT("UnitVariantSelection", "WeaponsLabel", "WEAPONS"));
	if (Content.Probe == nullptr)
	{
		AddMutedLine(NSLOCTEXT("UnitVariantSelection", "ReadingWeapons", "Reading the loadout..."));
		return;
	}
	const auto HasWeapon = [](const FUnitVariantProbeResult& Result, const FName WeaponRowName)
	{
		return Result.Weapons.ContainsByPredicate([WeaponRowName](const FUnitVariantWeaponStats& Weapon)
		{
			return Weapon.WeaponRowName == WeaponRowName;
		});
	};
	for (const FUnitVariantWeaponStats& Weapon : Content.Probe->Weapons)
	{
		const bool bIsGained = Content.BaseProbe != nullptr && not HasWeapon(*Content.BaseProbe, Weapon.WeaponRowName);
		const FUnitVariantWeaponStats* const BaseWeapon = Content.BaseProbe != nullptr
			                                                  ? UnitVariantStatComparison::FindComparableBaseWeapon(
				                                                  Weapon, *Content.Probe, *Content.BaseProbe)
			                                                  : nullptr;
		AddWeaponRow(Weapon, bIsGained ? EUnitVariantChange::Gained : EUnitVariantChange::Unchanged, BaseWeapon);
	}
	if (Content.BaseProbe != nullptr)
	{
		for (const FUnitVariantWeaponStats& BaseWeapon : Content.BaseProbe->Weapons)
		{
			if (not HasWeapon(*Content.Probe, BaseWeapon.WeaponRowName))
			{
				AddWeaponRow(BaseWeapon, EUnitVariantChange::Removed, nullptr);
			}
		}
	}
	if (Content.Probe->Weapons.IsEmpty() && (Content.BaseProbe == nullptr || Content.BaseProbe->Weapons.IsEmpty()))
	{
		AddMutedLine(NSLOCTEXT("UnitVariantSelection", "NoWeapons", "No weapons."));
	}
}

void UW_UnitVariantDetailPanel::AddComparisonSection(const FUnitVariantDetailContent& Content)
{
	// Gun changes already show in the weapon bars; this section only exists when health, speed or price differ.
	TArray<FUnitVariantStatRow> StatRows;
	if (Content.Probe != nullptr && Content.BaseProbe != nullptr)
	{
		StatRows = UnitVariantStatComparison::CompareWithBase(*Content.Probe, *Content.BaseProbe);
	}
	if (Content.CostPercent != nullptr)
	{
		StatRows.Append(UnitVariantStatComparison::ComparePriceWithBase(*Content.CostPercent));
	}
	if (StatRows.IsEmpty())
	{
		return;
	}
	AddSectionLabel(NSLOCTEXT("UnitVariantSelection", "ComparedLabel", "AGAINST BASE"));
	for (const FUnitVariantStatRow& StatRow : StatRows)
	{
		AddStatRow(StatRow);
	}
}

void UW_UnitVariantDetailPanel::AddAddOnArmorSection(const FUnitVariantDetailContent& Content)
{
	if (Content.Probe == nullptr)
	{
		return;
	}
	const bool bBaseHasArmor = Content.BaseProbe != nullptr && Content.BaseProbe->GetHasAddOnArmor();
	if (not Content.Probe->GetHasAddOnArmor() && not bBaseHasArmor)
	{
		return;
	}
	AddSectionLabel(NSLOCTEXT("UnitVariantSelection", "AddOnArmorLabel", "ADD-ON ARMOUR"));
	if (Content.Probe->GetHasAddOnArmor())
	{
		// Base itself (no BaseProbe) and variants that keep Base's panels carry no tag.
		const bool bIsGained = Content.BaseProbe != nullptr && not bBaseHasArmor;
		AddAddOnArmorRow(*Content.Probe, bIsGained ? EUnitVariantChange::Gained : EUnitVariantChange::Unchanged);
		return;
	}
	AddAddOnArmorRow(*Content.BaseProbe, EUnitVariantChange::Removed);
}

void UW_UnitVariantDetailPanel::AddAddOnArmorRow(const FUnitVariantProbeResult& Armor,
                                                 const EUnitVariantChange Change)
{
	using namespace UnitVariantDetailPanelLayout;
	const int32 MinMm = FMath::RoundToInt(Armor.MinAddOnArmorMm);
	const int32 MaxMm = FMath::RoundToInt(Armor.MaxAddOnArmorMm);
	const FText MmText = MinMm == MaxMm
		                     ? FText::Format(NSLOCTEXT("UnitVariantSelection", "AddOnArmorMm", "+{0} mm"),
		                                     FText::AsNumber(MaxMm))
		                     : FText::Format(NSLOCTEXT("UnitVariantSelection", "AddOnArmorMmRange", "+{0}-{1} mm"),
		                                     FText::AsNumber(MinMm), FText::AsNumber(MaxMm));

	// The well shows the bonus the way weapon wells without art show their calibre.
	UTextBlock* const WellText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	WellText->SetText(FText::Format(NSLOCTEXT("UnitVariantSelection", "AddOnArmorWell", "+{0}\nmm"),
	                                FText::AsNumber(MaxMm)));
	WellText->SetJustification(ETextJustify::Center);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		WellText, UnitVariantSelectionWidgets::MakeFont(M_Style.HeadingFont, CalibreFallbackFontSize),
		M_Style.TextColor);
	UScaleBox* const WellScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass());
	WellScale->SetStretch(EStretch::ScaleToFit);
	WellScale->SetStretchDirection(EStretchDirection::DownOnly);
	WellScale->SetContent(WellText);

	TArray<FText> Faces;
	if (Armor.bAddOnArmorCoversFront)
	{
		Faces.Add(NSLOCTEXT("UnitVariantSelection", "AddOnArmorFront", "front"));
	}
	if (Armor.bAddOnArmorCoversSides)
	{
		Faces.Add(NSLOCTEXT("UnitVariantSelection", "AddOnArmorSides", "sides"));
	}
	if (Armor.bAddOnArmorCoversRear)
	{
		Faces.Add(NSLOCTEXT("UnitVariantSelection", "AddOnArmorRear", "rear"));
	}
	// "front", "front and sides", "front, sides and rear".
	FText FacesText = Faces.IsEmpty() ? FText::GetEmpty() : Faces.Last();
	for (int32 FaceIndex = Faces.Num() - 2; FaceIndex >= 0; --FaceIndex)
	{
		FacesText = FText::Format(FaceIndex == Faces.Num() - 2
			                          ? NSLOCTEXT("UnitVariantSelection", "AddOnArmorFacesAnd", "{0} and {1}")
			                          : NSLOCTEXT("UnitVariantSelection", "AddOnArmorFacesComma", "{0}, {1}"),
		                          Faces[FaceIndex], FacesText);
	}
	// Short on purpose: the panel never scrolls (it ignores the mouse), so a long note would be cut off at the plate.
	const FText DetailText = FText::Format(
		NSLOCTEXT("UnitVariantSelection", "AddOnArmorDetail",
		          "{0} on the {1}. Hits shoot panels off and take the bonus with them; repairs refit them."),
		MmText, FacesText);
	const FText TitleText = Armor.AddOnArmorPanelCount > 0
		                        ? FText::Format(NSLOCTEXT("UnitVariantSelection", "AddOnArmorTitleCount",
		                                                  "{0} armour panels"),
		                                        FText::AsNumber(Armor.AddOnArmorPanelCount))
		                        : NSLOCTEXT("UnitVariantSelection", "AddOnArmorTitle", "Armour panels");
	UTextBlock* const DescriptionText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	DescriptionText->SetText(DetailText);
	DescriptionText->SetAutoWrapText(true);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		DescriptionText, UnitVariantSelectionWidgets::MakeFont(M_Style.BodyFont, BodyFontSize),
		M_Style.DescriptionColor);
	AddIconRow(WellScale, WeaponIconSize, TitleText, Change, DescriptionText);
}

void UW_UnitVariantDetailPanel::AddAbilityRow(const FUnitVariantAbilityCard& AbilityCard,
                                              const EUnitVariantChange Change)
{
	using namespace UnitVariantDetailPanelLayout;
	UImage* Icon = nullptr;
	if (IsValid(AbilityCard.Icon))
	{
		Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Icon->SetBrushFromTexture(AbilityCard.Icon);
	}
	URichTextBlock* const DescriptionText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass());
	DescriptionText->SetTextStyleSet(M_RichTextStyle);
	DescriptionText->SetAutoWrapText(true);
	DescriptionText->SetText(AbilityCard.Description);
	AddIconRow(Icon, AbilityIconSize, AbilityCard.Title, Change, DescriptionText);
}

void UW_UnitVariantDetailPanel::AddWeaponRow(const FUnitVariantWeaponStats& Weapon, const EUnitVariantChange Change,
                                             const FUnitVariantWeaponStats* BaseWeapon)
{
	using namespace UnitVariantDetailPanelLayout;
	UnitVariantWeaponWidgets::FStatIcons StatIcons;
	StatIcons.Damage = M_DamageStatIcon;
	StatIcons.Penetration = M_PenetrationStatIcon;
	StatIcons.Reload = M_ReloadStatIcon;
	StatIcons.Magazine = M_MagazineStatIcon;
	UWidget* const Icon = UnitVariantWeaponWidgets::BuildWeaponIcon(*WidgetTree, M_Style, M_WeaponCardTable, Weapon);
	UWidget* const StatBars = UnitVariantWeaponWidgets::BuildStatBars(*WidgetTree, M_Style, StatIcons, Weapon,
	                                                                  BaseWeapon);
	AddIconRow(Icon, WeaponIconSize, UnitVariantWeaponWidgets::GetWeaponTitle(Weapon), Change, StatBars);
}

void UW_UnitVariantDetailPanel::AddStatRow(const FUnitVariantStatRow& StatRow)
{
	using namespace UnitVariantDetailPanelLayout;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* const LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	LabelText->SetText(StatRow.Label);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		LabelText, UnitVariantSelectionWidgets::MakeFont(M_Style.BodyFont, BodyFontSize), M_Style.DescriptionColor);
	Row->AddChildToHorizontalBox(LabelText)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	// One arrow per step of change, pointing the way the stat moved; green when that helps the player.
	const FString Arrow = StatRow.bIsIncrease ? TEXT("\u25B2") : TEXT("\u25BC");
	UTextBlock* const ArrowsText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	ArrowsText->SetText(FText::FromString(FString::ChrN(StatRow.Steps, Arrow[0])));
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		ArrowsText, UnitVariantSelectionWidgets::MakeFont(M_Style.HeadingFont, BodyFontSize),
		StatRow.bIsBetter ? M_Style.BetterColor : M_Style.RemovedColor);
	Row->AddChildToHorizontalBox(ArrowsText)->SetPadding(ChangeArrowsPadding);
	AddToSection(Row);
}

void UW_UnitVariantDetailPanel::AddIconRow(UWidget* Icon, const FVector2D& IconSize, const FText& Title,
                                           const EUnitVariantChange Change, UWidget* Detail)
{
	using namespace UnitVariantDetailPanelLayout;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	USizeBox* const IconBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	IconBox->SetWidthOverride(IconSize.X);
	IconBox->SetHeightOverride(IconSize.Y);
	UBorder* const IconWell = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	IconWell->SetBrush(M_Style.UnitIconWell);
	IconWell->SetPadding(IconWellPadding);
	IconWell->SetContent(Icon);
	IconBox->SetContent(IconWell);
	Row->AddChildToHorizontalBox(IconBox)->SetVerticalAlignment(VAlign_Top);

	UVerticalBox* const TextColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(TextColumn);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextSlot->SetPadding(RowTextPadding);
	TextColumn->AddChildToVerticalBox(BuildTitleRow(Title, Change))->SetPadding(TitlePadding);
	TextColumn->AddChildToVerticalBox(Detail);
	if (Change == EUnitVariantChange::Removed)
	{
		Row->SetRenderOpacity(RemovedRowOpacity);
	}
	AddToSection(Row);
}

UWidget* UW_UnitVariantDetailPanel::BuildTitleRow(const FText& Title, const EUnitVariantChange Change)
{
	using namespace UnitVariantDetailPanelLayout;
	UHorizontalBox* const TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* const TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	TitleText->SetText(Title.ToUpper());
	TitleText->SetAutoWrapText(true);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		TitleText, UnitVariantSelectionWidgets::MakeFont(M_Style.HeadingFont, RowTitleFontSize), M_Style.TextColor);
	TitleRow->AddChildToHorizontalBox(TitleText)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	if (Change == EUnitVariantChange::Unchanged)
	{
		return TitleRow;
	}
	const bool bIsGained = Change == EUnitVariantChange::Gained;
	UTextBlock* const ChangeTag = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	ChangeTag->SetText(bIsGained
		                   ? NSLOCTEXT("UnitVariantSelection", "Gained", "NEW")
		                   : NSLOCTEXT("UnitVariantSelection", "Removed", "REMOVED"));
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		ChangeTag, UnitVariantSelectionWidgets::MakeFont(M_Style.HeadingFont, ChangeTagFontSize, LabelLetterSpacing),
		bIsGained ? M_Style.AccentColor : M_Style.RemovedColor);
	UHorizontalBoxSlot* const TagSlot = TitleRow->AddChildToHorizontalBox(ChangeTag);
	TagSlot->SetVerticalAlignment(VAlign_Top);
	TagSlot->SetPadding(ChangeTagPadding);
	return TitleRow;
}

void UW_UnitVariantDetailPanel::AddSectionLabel(const FText& Label)
{
	using namespace UnitVariantDetailPanelLayout;
	UTextBlock* const LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	LabelText->SetText(Label);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		LabelText, UnitVariantSelectionWidgets::MakeFont(M_Style.HeadingFont, LabelFontSize, LabelLetterSpacing),
		M_Style.LabelColor);
	const bool bIsFirstSection = M_SectionColumn->GetChildrenCount() == 0;
	M_SectionColumn->AddChildToVerticalBox(LabelText)->SetPadding(
		bIsFirstSection ? FirstSectionLabelPadding : SectionLabelPadding);
	bM_NextRowFollowsLabel = true;
}

void UW_UnitVariantDetailPanel::AddMutedLine(const FText& Text)
{
	using namespace UnitVariantDetailPanelLayout;
	UTextBlock* const MutedText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	MutedText->SetText(Text);
	MutedText->SetAutoWrapText(true);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(
		MutedText, UnitVariantSelectionWidgets::MakeFont(M_Style.BodyFont, BodyFontSize), M_Style.MutedTextColor);
	M_SectionColumn->AddChildToVerticalBox(MutedText);
}

void UW_UnitVariantDetailPanel::AddToSection(UWidget* Row)
{
	using namespace UnitVariantDetailPanelLayout;
	// The first row of a section sits right under its label; later rows keep the row spacing.
	M_SectionColumn->AddChildToVerticalBox(Row)->SetPadding(
		FMargin(0.f, bM_NextRowFollowsLabel ? 0.f : RowSpacing, 0.f, 0.f));
	bM_NextRowFollowsLabel = false;
}

bool UW_UnitVariantDetailPanel::GetIsValidPlate() const
{
	if (IsValid(M_Plate) && IsValid(M_SectionColumn) && IsValid(M_VariantNameText) && IsValid(M_GlassPane)
		&& IsValid(M_GlassSheen) && IsValid(M_GlassBlur))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Plate", "GetIsValidPlate", this);
	return false;
}
