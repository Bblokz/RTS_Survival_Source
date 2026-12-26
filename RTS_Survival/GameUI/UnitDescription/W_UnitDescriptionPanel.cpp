// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_UnitDescriptionPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Misc/App.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantAbilityCards.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantStatComparison.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "Slate/SlateBrushAsset.h"

#define LOCTEXT_NAMESPACE "UnitDescription"

namespace UnitDescriptionPanelStyle
{
	const TCHAR* const WeaponIconColumn = TEXT("Slate");

	// sRGB values of the approved design (D2).
	const FLinearColor Teal(FColor(0x52, 0xE3, 0xCD));
	const FLinearColor FilledPip(FColor(0x3F, 0xF0, 0xFF));
	const FLinearColor EmptyPip(1.f, 1.f, 1.f, 0.14f);
	const FLinearColor BlockFill(FLinearColor(FColor(8, 11, 12)).CopyWithNewOpacity(0.72f));
	const FLinearColor HeaderFill(FColor(8, 11, 12));
	const FLinearColor WellFill(FColor(12, 15, 16));
	const FLinearColor RestingFrame(FColor(0x4B, 0x53, 0x54));
	const FLinearColor CardFrame(FColor(0x3F, 0x47, 0x48));
	const FLinearColor BodyColor(FColor(0xEC, 0xE8, 0xDC));
	const FLinearColor PictogramColor(FColor(0xC9, 0xC7, 0xBD));
	constexpr float RestingWeaponOpacity = 0.5f;

	constexpr int32 HeadingFontSize = 15;
	constexpr int32 HeadingOutline = 2;
	constexpr int32 BodyFontSize = 12;
	constexpr int32 SmallFontSize = 11;

	constexpr float StatIconSize = 18.f;
	constexpr float StatNameWidth = 88.f;
	const FVector2D PipSize(13.f, 11.f);
	constexpr float PipGap = 2.f;
	constexpr float StatRowGap = 6.f;

	constexpr int32 WeaponColumns = 3;
	const FVector2D WeaponIconSize(79.f, 48.f);
	constexpr int32 AbilityColumns = 2;
	constexpr float AbilityIconSize = 36.f;
	// Two cards and their gaps end where the weapon block ends.
	constexpr float AbilityCardWidth = 143.f;
	constexpr float AbilityCardGap = 3.f;
	constexpr float EffectIconSize = 34.f;
	constexpr float PictureSize = 52.f;
	constexpr float SectionGap = 9.f;
	// The rows below the block start where the rows inside it do: frame, black lines and inner padding.
	const FMargin BlockPadding(9.f, 8.f);
	constexpr float BlockFrameWidth = 4.f;

	/** A few titles in the button table are written as one word, like "DigIn". */
	FText MakeAbilityTitle(const FText& TableTitle)
	{
		const FString Title = TableTitle.ToString();
		constexpr bool bIsBool = false;
		return Title.Contains(TEXT(" ")) ? TableTitle : FText::FromString(FName::NameToDisplayString(Title, bIsBool));
	}
}

void UW_UnitDescriptionPanel::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (IsValid(WidgetTree) && WidgetTree->RootWidget == nullptr)
	{
		BuildWidgets();
	}
}

bool UW_UnitDescriptionPanel::ShowTrainingOption(const FTrainingOption& TrainingOption)
{
	if (not IsValid(Catalog))
	{
		return ShowContent(FUnitDescriptionContent());
	}
	return ShowContent(UnitDescriptionContentBuilder::BuildForOption(this, *Catalog, TrainingOption));
}

bool UW_UnitDescriptionPanel::ShowUnit(AActor& Unit, const FTrainingOption& TrainingOption)
{
	if (not IsValid(Catalog))
	{
		return ShowContent(FUnitDescriptionContent());
	}
	return ShowContent(UnitDescriptionContentBuilder::BuildForUnit(*Catalog, Unit, TrainingOption));
}

bool UW_UnitDescriptionPanel::ShowContent(const FUnitDescriptionContent& Content)
{
	M_Weapons = Content.Weapons;
	M_WeaponCycle.Start(M_Weapons.Num());
	M_LastTickSeconds = FApp::GetCurrentTime();
	if (Content.GetIsEmpty() || not IsValid(Catalog))
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return false;
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	FillWeapons(Content.Weapons);
	SetRowLevel(M_HealthRow, Content.HealthLevel);
	SetRowLevel(M_ArmorRow, Content.ArmorLevel);
	SetRowLevel(M_SpeedRow, Content.SpeedLevel);
	FillAbilities(Content.Abilities);
	const bool bHasHull = Content.HealthLevel != FUnitDescriptionContent::NoRow;
	M_HullRows->SetVisibility(bHasHull ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	M_HullAndAbilities->SetVisibility(bHasHull || not Content.Abilities.IsEmpty()
		                                  ? ESlateVisibility::HitTestInvisible
		                                  : ESlateVisibility::Collapsed);
	FillEffects(Content.Effects);
	FillPictures(Content.PicturesCaption, Content.Pictures);
	return true;
}

FText UW_UnitDescriptionPanel::GetShownWeaponName() const
{
	return IsValid(M_WeaponName) ? M_WeaponName->GetText() : FText::GetEmpty();
}

void UW_UnitDescriptionPanel::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const double NowSeconds = FApp::GetCurrentTime();
	const float ElapsedSeconds = static_cast<float>(NowSeconds - M_LastTickSeconds);
	M_LastTickSeconds = NowSeconds;
	if (M_WeaponCycle.Advance(ElapsedSeconds))
	{
		DrawShownWeapon();
	}
}

void UW_UnitDescriptionPanel::BuildWidgets()
{
	using namespace UnitDescriptionPanelStyle;
	UVerticalBox* const Root = WidgetTree->ConstructWidget<UVerticalBox>();
	WidgetTree->RootWidget = Root;
	M_WeaponBlock = BuildWeaponBlock();
	Root->AddChildToVerticalBox(M_WeaponBlock)->SetPadding(FMargin(0.f, 0.f, 0.f, SectionGap));
	M_HullAndAbilities = BuildHullAndAbilities();
	Root->AddChildToVerticalBox(M_HullAndAbilities)->SetPadding(FMargin(0.f, 0.f, 0.f, SectionGap));
	M_EffectBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Root->AddChildToVerticalBox(M_EffectBox);
	M_PicturesBox = BuildPicturesBox();
	Root->AddChildToVerticalBox(M_PicturesBox)->SetHorizontalAlignment(HAlign_Left);
}

UWidget* UW_UnitDescriptionPanel::BuildWeaponBlock()
{
	using namespace UnitDescriptionPanelStyle;
	M_WeaponName = BuildText(HeadingFontSize, Teal);
	if (IsValid(Catalog) && Catalog->HeadingFont.HasValidFont())
	{
		FSlateFontInfo Font = Catalog->HeadingFont;
		Font.Size = HeadingFontSize;
		M_WeaponName->SetFont(Font);
	}
	FSlateFontInfo OutlinedFont = M_WeaponName->GetFont();
	OutlinedFont.OutlineSettings.OutlineSize = HeadingOutline;
	OutlinedFont.OutlineSettings.OutlineColor = FLinearColor::Black;
	M_WeaponName->SetFont(OutlinedFont);

	M_DamageRow = BuildStatRow(IsValid(Catalog) ? Catalog->DamageIcon : nullptr, LOCTEXT("Damage", "Damage"));
	M_PenetrationRow = BuildStatRow(IsValid(Catalog) ? Catalog->PenetrationIcon : nullptr,
	                                LOCTEXT("Penetration", "Penetration"));
	M_FireRateRow = BuildStatRow(IsValid(Catalog) ? Catalog->FireRateIcon : nullptr, LOCTEXT("FireRate", "Fire rate"));
	UVerticalBox* const Stats = WidgetTree->ConstructWidget<UVerticalBox>();
	Stats->AddChildToVerticalBox(M_DamageRow.Row);
	Stats->AddChildToVerticalBox(M_PenetrationRow.Row)->SetPadding(FMargin(0.f, StatRowGap));
	Stats->AddChildToVerticalBox(M_FireRateRow.Row);

	M_WeaponGrid = WidgetTree->ConstructWidget<UUniformGridPanel>();
	M_WeaponGrid->SetSlotPadding(FMargin(3.f, 2.f));
	UHorizontalBox* const Inside = WidgetTree->ConstructWidget<UHorizontalBox>();
	Inside->AddChildToHorizontalBox(Stats)->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* const GridSlot = Inside->AddChildToHorizontalBox(M_WeaponGrid);
	GridSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	GridSlot->SetVerticalAlignment(VAlign_Center);

	UVerticalBox* const Block = WidgetTree->ConstructWidget<UVerticalBox>();
	Block->AddChildToVerticalBox(BuildBorder(HeaderFill, FMargin(9.f, 2.f), M_WeaponName));
	USizeBox* const HeaderLine = WidgetTree->ConstructWidget<USizeBox>();
	HeaderLine->SetHeightOverride(1.f);
	HeaderLine->SetContent(BuildBorder(Teal, FMargin(0.f)));
	Block->AddChildToVerticalBox(HeaderLine);
	Block->AddChildToVerticalBox(BuildBorder(BlockFill, BlockPadding, Inside));
	// Black line, two units of teal, black line.
	UBorder* const InnerLine = BuildBorder(FLinearColor::Black, FMargin(1.f), Block);
	UBorder* const Frame = BuildBorder(Teal, FMargin(2.f), InnerLine);
	return BuildBorder(FLinearColor::Black, FMargin(1.f), Frame);
}

UWidget* UW_UnitDescriptionPanel::BuildHullAndAbilities()
{
	using namespace UnitDescriptionPanelStyle;
	M_HealthRow = BuildStatRow(IsValid(Catalog) ? Catalog->HealthIcon : nullptr, LOCTEXT("Health", "Health"));
	M_ArmorRow = BuildStatRow(IsValid(Catalog) ? Catalog->ArmorIcon : nullptr, LOCTEXT("Armor", "Armor"));
	M_SpeedRow = BuildStatRow(IsValid(Catalog) ? Catalog->SpeedIcon : nullptr, LOCTEXT("Speed", "Speed"));
	UVerticalBox* const HullRows = WidgetTree->ConstructWidget<UVerticalBox>();
	for (const FUnitDescriptionStatRow* const StatRow : {&M_HealthRow, &M_ArmorRow, &M_SpeedRow})
	{
		HullRows->AddChildToVerticalBox(StatRow->Row)->SetPadding(FMargin(0.f, 0.f, 0.f, StatRowGap));
	}
	M_HullRows = HullRows;

	// Each row as high as its own cards: one long name must not spread the other rows.
	M_AbilityGrid = WidgetTree->ConstructWidget<UGridPanel>();
	UHorizontalBox* const Box = WidgetTree->ConstructWidget<UHorizontalBox>();
	UHorizontalBoxSlot* const HullSlot = Box->AddChildToHorizontalBox(M_HullRows);
	HullSlot->SetPadding(FMargin(BlockFrameWidth + BlockPadding.Left, 3.f, 12.f, 0.f));
	Box->AddChildToHorizontalBox(M_AbilityGrid)->SetVerticalAlignment(VAlign_Top);
	return Box;
}

UWidget* UW_UnitDescriptionPanel::BuildPicturesBox()
{
	using namespace UnitDescriptionPanelStyle;
	M_PicturesCaption = BuildText(SmallFontSize, PictogramColor);
	M_PicturesRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBox* const Box = WidgetTree->ConstructWidget<UVerticalBox>();
	Box->AddChildToVerticalBox(M_PicturesCaption)->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
	Box->AddChildToVerticalBox(M_PicturesRow);
	return BuildBorder(CardFrame, FMargin(1.f), BuildBorder(WellFill, FMargin(9.f, 7.f), Box));
}

FUnitDescriptionStatRow UW_UnitDescriptionPanel::BuildStatRow(UTexture2D* StatIcon, const FText& Name)
{
	using namespace UnitDescriptionPanelStyle;
	FUnitDescriptionStatRow StatRow;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	StatRow.Row = Row;
	USizeBox* const IconBox = WidgetTree->ConstructWidget<USizeBox>();
	IconBox->SetWidthOverride(StatIconSize);
	IconBox->SetHeightOverride(StatIconSize);
	UImage* const Icon = WidgetTree->ConstructWidget<UImage>();
	Icon->SetBrushFromTexture(StatIcon);
	Icon->SetColorAndOpacity(PictogramColor);
	IconBox->SetContent(Icon);
	Row->AddChildToHorizontalBox(IconBox)->SetVerticalAlignment(VAlign_Center);

	USizeBox* const NameBox = WidgetTree->ConstructWidget<USizeBox>();
	NameBox->SetWidthOverride(StatNameWidth);
	UTextBlock* const NameText = BuildText(BodyFontSize, BodyColor);
	NameText->SetText(Name);
	NameBox->SetContent(NameText);
	UHorizontalBoxSlot* const NameSlot = Row->AddChildToHorizontalBox(NameBox);
	NameSlot->SetPadding(FMargin(8.f, 0.f, 4.f, 0.f));
	NameSlot->SetVerticalAlignment(VAlign_Center);

	for (int32 PipIndex = 0; PipIndex < UnitVariantStatComparison::MaxStatLevel; ++PipIndex)
	{
		USizeBox* const PipBox = WidgetTree->ConstructWidget<USizeBox>();
		PipBox->SetWidthOverride(PipSize.X);
		PipBox->SetHeightOverride(PipSize.Y);
		// The default brush is a plain white quad; its tint makes it a filled or an empty dot.
		UImage* const Pip = WidgetTree->ConstructWidget<UImage>();
		Pip->SetColorAndOpacity(EmptyPip);
		PipBox->SetContent(Pip);
		UHorizontalBoxSlot* const PipSlot = Row->AddChildToHorizontalBox(PipBox);
		PipSlot->SetVerticalAlignment(VAlign_Center);
		PipSlot->SetPadding(FMargin(0.f, 0.f, PipGap, 0.f));
		StatRow.Pips.Add(Pip);
	}
	return StatRow;
}

FUnitDescriptionWeaponSlot UW_UnitDescriptionPanel::BuildWeaponSlot()
{
	using namespace UnitDescriptionPanelStyle;
	FUnitDescriptionWeaponSlot WeaponSlot;
	WeaponSlot.Icon = WidgetTree->ConstructWidget<UImage>();
	// Weapon icons are not all the same shape.
	UScaleBox* const IconScale = WidgetTree->ConstructWidget<UScaleBox>();
	IconScale->SetStretch(EStretch::ScaleToFit);
	IconScale->SetContent(WeaponSlot.Icon);
	WeaponSlot.Frame = BuildBorder(RestingFrame, FMargin(2.f), BuildBorder(WellFill, FMargin(0.f), IconScale));
	USizeBox* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(WeaponIconSize.X);
	Box->SetHeightOverride(WeaponIconSize.Y);
	Box->SetContent(WeaponSlot.Frame);
	WeaponSlot.Slot = Box;
	return WeaponSlot;
}

FUnitDescriptionIconLine UW_UnitDescriptionPanel::BuildEffectLine()
{
	using namespace UnitDescriptionPanelStyle;
	FUnitDescriptionIconLine EffectLine;
	EffectLine.Icon = WidgetTree->ConstructWidget<UImage>();
	USizeBox* const IconBox = WidgetTree->ConstructWidget<USizeBox>();
	IconBox->SetWidthOverride(EffectIconSize);
	IconBox->SetHeightOverride(EffectIconSize);
	IconBox->SetContent(EffectLine.Icon);
	EffectLine.Text = BuildText(BodyFontSize, BodyColor);
	UHorizontalBox* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Line->AddChildToHorizontalBox(IconBox)->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* const TextSlot = Line->AddChildToHorizontalBox(EffectLine.Text);
	TextSlot->SetPadding(FMargin(9.f, 0.f, 0.f, 0.f));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	EffectLine.Line = Line;
	return EffectLine;
}

FUnitDescriptionIconLine UW_UnitDescriptionPanel::BuildAbilityCard()
{
	using namespace UnitDescriptionPanelStyle;
	FUnitDescriptionIconLine Card;
	Card.Icon = WidgetTree->ConstructWidget<UImage>();
	USizeBox* const IconBox = WidgetTree->ConstructWidget<USizeBox>();
	IconBox->SetWidthOverride(AbilityIconSize);
	IconBox->SetHeightOverride(AbilityIconSize);
	IconBox->SetContent(Card.Icon);
	Card.Text = BuildText(SmallFontSize, BodyColor);
	Card.Text->SetAutoWrapText(true);
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Row->AddChildToHorizontalBox(IconBox)->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(Card.Text);
	TextSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	USizeBox* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(AbilityCardWidth);
	Box->SetContent(BuildBorder(CardFrame, FMargin(1.f), BuildBorder(WellFill, FMargin(4.f, 3.f), Row)));
	Card.Line = Box;
	return Card;
}

UTextBlock* UW_UnitDescriptionPanel::BuildText(const int32 FontSize, const FLinearColor& Color)
{
	UTextBlock* const Text = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = IsValid(Catalog) && Catalog->BodyFont.HasValidFont() ? Catalog->BodyFont : Text->GetFont();
	Font.Size = FontSize;
	Text->SetFont(Font);
	Text->SetColorAndOpacity(Color);
	Text->SetShadowOffset(FVector2D(1.f, 1.f));
	Text->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
	return Text;
}

UBorder* UW_UnitDescriptionPanel::BuildBorder(const FLinearColor& Color, const FMargin& Inset, UWidget* Content)
{
	// The default border brush is a plain white quad; its tint is the fill.
	UBorder* const Border = WidgetTree->ConstructWidget<UBorder>();
	Border->SetBrushColor(Color);
	Border->SetPadding(Inset);
	if (Content != nullptr)
	{
		Border->SetContent(Content);
	}
	return Border;
}

void UW_UnitDescriptionPanel::FillWeapons(const TArray<FUnitDescriptionWeaponView>& Weapons)
{
	using namespace UnitDescriptionPanelStyle;
	M_WeaponBlock->SetVisibility(Weapons.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	while (M_WeaponSlots.Num() < Weapons.Num())
	{
		const int32 SlotIndex = M_WeaponSlots.Num();
		const FUnitDescriptionWeaponSlot& NewSlot = M_WeaponSlots.Add_GetRef(BuildWeaponSlot());
		M_WeaponGrid->AddChildToUniformGrid(NewSlot.Slot, SlotIndex / WeaponColumns, SlotIndex % WeaponColumns);
	}
	for (int32 SlotIndex = 0; SlotIndex < M_WeaponSlots.Num(); ++SlotIndex)
	{
		const FUnitDescriptionWeaponSlot& WeaponSlot = M_WeaponSlots[SlotIndex];
		if (not Weapons.IsValidIndex(SlotIndex))
		{
			WeaponSlot.Slot->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		WeaponSlot.Slot->SetVisibility(ESlateVisibility::HitTestInvisible);
		USlateBrushAsset* const IconBrush = Cast<USlateBrushAsset>(UnitVariantAbilityCards::FindRowObject(
			Catalog->WeaponIconTable, Weapons[SlotIndex].WeaponRow, WeaponIconColumn));
		WeaponSlot.Icon->SetVisibility(IsValid(IconBrush) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (IsValid(IconBrush))
		{
			WeaponSlot.Icon->SetBrushFromAsset(IconBrush);
		}
	}
	if (not Weapons.IsEmpty())
	{
		DrawShownWeapon();
	}
}

void UW_UnitDescriptionPanel::FillAbilities(const TArray<FUnitAbilityEntry>& Abilities)
{
	using namespace UnitDescriptionPanelStyle;
	int32 CardCount = 0;
	for (const FUnitAbilityEntry& Ability : Abilities)
	{
		FUnitVariantAbilityCard CardData;
		if (not UnitVariantAbilityCards::FindAbilityCard(Catalog->AbilityCardTable, Ability, CardData))
		{
			continue;
		}
		if (not M_AbilityCards.IsValidIndex(CardCount))
		{
			const FUnitDescriptionIconLine& NewCard = M_AbilityCards.Add_GetRef(BuildAbilityCard());
			M_AbilityGrid->AddChildToGrid(NewCard.Line, CardCount / AbilityColumns, CardCount % AbilityColumns)
			             ->SetPadding(FMargin(AbilityCardGap));
		}
		const FUnitDescriptionIconLine& Card = M_AbilityCards[CardCount];
		Card.Line->SetVisibility(ESlateVisibility::HitTestInvisible);
		Card.Icon->SetBrushFromTexture(CardData.Icon);
		Card.Text->SetText(MakeAbilityTitle(CardData.Title));
		++CardCount;
	}
	for (int32 CardIndex = CardCount; CardIndex < M_AbilityCards.Num(); ++CardIndex)
	{
		M_AbilityCards[CardIndex].Line->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UW_UnitDescriptionPanel::FillEffects(const TArray<FUnitDescriptionEffect>& Effects)
{
	using namespace UnitDescriptionPanelStyle;
	while (M_EffectLines.Num() < Effects.Num())
	{
		const FUnitDescriptionIconLine& NewLine = M_EffectLines.Add_GetRef(BuildEffectLine());
		M_EffectBox->AddChildToVerticalBox(NewLine.Line)->SetPadding(FMargin(0.f, 0.f, 0.f, StatRowGap));
	}
	for (int32 LineIndex = 0; LineIndex < M_EffectLines.Num(); ++LineIndex)
	{
		const FUnitDescriptionIconLine& EffectLine = M_EffectLines[LineIndex];
		const bool bIsUsed = Effects.IsValidIndex(LineIndex);
		EffectLine.Line->SetVisibility(bIsUsed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bIsUsed)
		{
			EffectLine.Icon->SetBrushFromTexture(Effects[LineIndex].Icon);
			EffectLine.Text->SetText(Effects[LineIndex].Text);
		}
	}
}

void UW_UnitDescriptionPanel::FillPictures(const FText& Caption, const TArray<TObjectPtr<UTexture2D>>& Pictures)
{
	using namespace UnitDescriptionPanelStyle;
	const int32 PictureCount = Pictures.Num();
	M_PicturesBox->SetVisibility(PictureCount > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (PictureCount == 0)
	{
		return;
	}
	M_PicturesCaption->SetText(Caption);
	while (M_Pictures.Num() < PictureCount)
	{
		USizeBox* const PictureBox = WidgetTree->ConstructWidget<USizeBox>();
		PictureBox->SetWidthOverride(PictureSize);
		PictureBox->SetHeightOverride(PictureSize);
		UImage* const Picture = WidgetTree->ConstructWidget<UImage>();
		PictureBox->SetContent(Picture);
		M_PicturesRow->AddChildToHorizontalBox(PictureBox)->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
		M_Pictures.Add(Picture);
	}
	for (int32 PictureIndex = 0; PictureIndex < M_Pictures.Num(); ++PictureIndex)
	{
		const bool bIsUsed = PictureIndex < PictureCount;
		M_Pictures[PictureIndex]->SetVisibility(bIsUsed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bIsUsed)
		{
			M_Pictures[PictureIndex]->SetBrushFromTexture(Pictures[PictureIndex]);
		}
	}
}

void UW_UnitDescriptionPanel::DrawShownWeapon() const
{
	using namespace UnitDescriptionPanelStyle;
	const int32 ShownIndex = M_WeaponCycle.GetShownWeapon();
	const int32 PreviousIndex = M_WeaponCycle.GetPreviousWeapon();
	if (not M_Weapons.IsValidIndex(ShownIndex) || not M_Weapons.IsValidIndex(PreviousIndex))
	{
		return;
	}
	const FUnitDescriptionWeaponView& Shown = M_Weapons[ShownIndex];
	const FUnitDescriptionWeaponView& Previous = M_Weapons[PreviousIndex];
	const float FadeAlpha = M_WeaponCycle.GetFadeAlpha();
	// The old name fades out in the first half, the new one in during the second.
	const bool bShowsNewName = FadeAlpha >= 0.5f;
	M_WeaponName->SetText(bShowsNewName ? Shown.Name : Previous.Name);
	M_WeaponName->SetRenderOpacity(FMath::Abs(FadeAlpha * 2.f - 1.f));
	DrawPips(M_DamageRow, Previous.DamageLevel, Shown.DamageLevel, FadeAlpha);
	DrawPips(M_PenetrationRow, Previous.PenetrationLevel, Shown.PenetrationLevel, FadeAlpha);
	DrawPips(M_FireRateRow, Previous.FireRateLevel, Shown.FireRateLevel, FadeAlpha);
	for (int32 SlotIndex = 0; SlotIndex < FMath::Min(M_Weapons.Num(), M_WeaponSlots.Num()); ++SlotIndex)
	{
		const float From = SlotIndex == PreviousIndex ? 1.f : 0.f;
		const float To = SlotIndex == ShownIndex ? 1.f : 0.f;
		const float Lit = FMath::Lerp(From, To, FadeAlpha);
		M_WeaponSlots[SlotIndex].Frame->SetBrushColor(FMath::Lerp(RestingFrame, Teal, Lit));
		M_WeaponSlots[SlotIndex].Icon->SetRenderOpacity(FMath::Lerp(RestingWeaponOpacity, 1.f, Lit));
	}
}

void UW_UnitDescriptionPanel::DrawPips(const FUnitDescriptionStatRow& Row, const int32 PreviousLevel, const int32 Level,
                                       const float FadeAlpha) const
{
	using namespace UnitDescriptionPanelStyle;
	for (int32 PipIndex = 0; PipIndex < Row.Pips.Num(); ++PipIndex)
	{
		const FLinearColor& From = PipIndex < PreviousLevel ? FilledPip : EmptyPip;
		const FLinearColor& To = PipIndex < Level ? FilledPip : EmptyPip;
		Row.Pips[PipIndex]->SetColorAndOpacity(FMath::Lerp(From, To, FadeAlpha));
	}
}

void UW_UnitDescriptionPanel::SetRowLevel(const FUnitDescriptionStatRow& Row, const int32 Level) const
{
	const bool bIsShown = Level != FUnitDescriptionContent::NoRow;
	Row.Row->SetVisibility(bIsShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bIsShown)
	{
		DrawPips(Row, Level, Level, 1.f);
	}
}

#undef LOCTEXT_NAMESPACE
