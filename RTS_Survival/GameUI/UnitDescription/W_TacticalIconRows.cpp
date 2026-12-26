// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_TacticalIconRows.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/GameUI/TacticalIcons/TacticalIconCatalog.h"
#include "UnitDescriptionCatalog.h"

namespace TacticalIconRowsStyle
{
	// A picture has room for a badge in both bottom corners.
	constexpr int32 MaxRows = 2;
	constexpr float BadgeSize = 32.f;
	const FMargin TextPadding(9.f, 0.f, 0.f, 0.f);
	const FMargin RowPadding(0.f, 0.f, 0.f, 4.f);
	constexpr int32 FontSize = 12;
	const FLinearColor HighlightColor(FColor(0x52, 0xE3, 0xCD));
	const FLinearColor BodyColor(FColor(0xEC, 0xE8, 0xDC));
}

void UW_TacticalIconRows::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (IsValid(WidgetTree) && WidgetTree->RootWidget == nullptr)
	{
		BuildWidgets();
	}
}

void UW_TacticalIconRows::BuildWidgets()
{
	using namespace TacticalIconRowsStyle;
	UVerticalBox* const Root = WidgetTree->ConstructWidget<UVerticalBox>();
	WidgetTree->RootWidget = Root;
	for (int32 RowIndex = 0; RowIndex < MaxRows; ++RowIndex)
	{
		UImage* const Badge = WidgetTree->ConstructWidget<UImage>();
		USizeBox* const BadgeBox = WidgetTree->ConstructWidget<USizeBox>();
		BadgeBox->SetWidthOverride(BadgeSize);
		BadgeBox->SetHeightOverride(BadgeSize);
		BadgeBox->SetContent(Badge);
		UTextBlock* const ClassText = BuildText(HighlightColor);
		UTextBlock* const MeaningText = BuildText(BodyColor);
		UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->AddChildToHorizontalBox(BadgeBox)->SetVerticalAlignment(VAlign_Center);
		UHorizontalBoxSlot* const ClassSlot = Row->AddChildToHorizontalBox(ClassText);
		ClassSlot->SetPadding(TextPadding);
		ClassSlot->SetVerticalAlignment(VAlign_Center);
		Row->AddChildToHorizontalBox(MeaningText)->SetVerticalAlignment(VAlign_Center);
		Root->AddChildToVerticalBox(Row)->SetPadding(RowPadding);
		M_Rows.Add(Row);
		M_Badges.Add(Badge);
		M_ClassTexts.Add(ClassText);
		M_MeaningTexts.Add(MeaningText);
	}
}

UTextBlock* UW_TacticalIconRows::BuildText(const FLinearColor& Color)
{
	UTextBlock* const Text = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = IsValid(Catalog) && Catalog->BodyFont.HasValidFont() ? Catalog->BodyFont : Text->GetFont();
	Font.Size = TacticalIconRowsStyle::FontSize;
	Text->SetFont(Font);
	Text->SetColorAndOpacity(Color);
	Text->SetShadowOffset(FVector2D(1.f, 1.f));
	Text->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
	return Text;
}

void UW_TacticalIconRows::ShowForPortrait(const UImage* Portrait)
{
	(void)ShowForPicture(IsValid(Portrait) ? Portrait->GetBrush().GetResourceObject() : nullptr);
}

bool UW_TacticalIconRows::ShowForPicture(const UObject* PictureResource)
{
	TArray<const FTacticalIconInfo*> Icons;
	if (IsValid(PictureResource) && IsValid(Catalog) && IsValid(Catalog->TacticalIcons))
	{
		Catalog->TacticalIcons->GetIconsForPortrait(PictureResource, Icons);
	}
	SetVisibility(Icons.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	for (int32 RowIndex = 0; RowIndex < M_Rows.Num(); ++RowIndex)
	{
		const bool bIsUsed = Icons.IsValidIndex(RowIndex);
		M_Rows[RowIndex]->SetVisibility(bIsUsed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bIsUsed)
		{
			M_Badges[RowIndex]->SetBrushFromTexture(Icons[RowIndex]->BadgeTexture, false);
			const FString Line = Icons[RowIndex]->Description.ToString();
			const int32 HighlightLength = Line.Find(TEXT(":")) + 1;
			const bool bIsExplained = HighlightLength > 0;
			M_ClassTexts[RowIndex]->SetText(FText::FromString(bIsExplained ? Line.Left(HighlightLength) : Line));
			M_MeaningTexts[RowIndex]->SetText(
				bIsExplained ? FText::FromString(Line.Mid(HighlightLength)) : FText::GetEmpty());
		}
	}
	return not Icons.IsEmpty();
}
