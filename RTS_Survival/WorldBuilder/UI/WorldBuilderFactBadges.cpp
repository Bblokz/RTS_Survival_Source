// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFactBadges.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "WorldBuilderControls.h"

namespace WorldBuilderFactBadgesPrivate
{
	// 16 pixels at 1280x720. Three of them and their gaps fit on a tile of 84.
	constexpr float BadgeSize = 24.f;
	constexpr float IconPadding = 1.5f;
	constexpr float BadgeGap = 2.f;
	// Darker than the panels, so that a badge also stands out on a picture of snow or a black wreck.
	const FLinearColor PlateFill(0.004f, 0.005f, 0.006f, 0.88f);
	const FLinearColor PlateRim(0.05f, 0.05f, 0.05f, 0.9f);
	constexpr float PlateCorner = 4.f;

	void AddRow(const FWorldBuilderParts& Parts, UVerticalBox& Rows, const TConstArrayView<const TCHAR*> Icons,
	            const TFunctionRef<UTexture2D*(const TCHAR*)> LoadIcon)
	{
		FSlateBrush PlateBrush = RTSSteel::RoundedBrush(PlateFill, PlateRim);
		PlateBrush.OutlineSettings.CornerRadii = FVector4(PlateCorner, PlateCorner, PlateCorner, PlateCorner);
		UHorizontalBox* const Row = Parts.Tree.ConstructWidget<UHorizontalBox>();
		for (const TCHAR* const Icon : Icons)
		{
			UTexture2D* const Picture = LoadIcon(Icon);
			if (not IsValid(Picture))
			{
				continue;
			}
			UBorder* const Plate = Parts.Tree.ConstructWidget<UBorder>();
			Plate->SetBrush(PlateBrush);
			Plate->SetPadding(FMargin(IconPadding));
			Plate->SetContent(Parts.Steel().MakeImage(RTSSteel::WholeBrush(Picture)));
			Row->AddChildToHorizontalBox(Parts.MakeSized(*Plate, BadgeSize, BadgeSize))
			   ->SetPadding(FMargin(0.f, 0.f, BadgeGap, 0.f));
		}
		if (Row->HasAnyChildren())
		{
			Rows.AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, BadgeGap, 0.f, 0.f));
		}
	}
}

UWidget* WorldBuilderFactBadges::Make(const FWorldBuilderParts& Parts, const EWorldBuilderObjectFact Facts,
                                      const TFunctionRef<UTexture2D*(const TCHAR*)> LoadIcon)
{
	using namespace WorldBuilderFactBadgesPrivate;
	if (Facts == EWorldBuilderObjectFact::None)
	{
		return nullptr;
	}
	UVerticalBox* const Rows = Parts.Tree.ConstructWidget<UVerticalBox>();
	AddRow(Parts, *Rows, WorldBuilderObjectFacts::GetSoundIcons(Facts), LoadIcon);
	AddRow(Parts, *Rows, WorldBuilderObjectFacts::GetBadgeIcons(Facts), LoadIcon);
	// The button under it takes the mouse.
	Rows->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Rows;
}

FText WorldBuilderFactBadges::GetTip(const FText& ObjectName, const EWorldBuilderObjectFact Facts)
{
	const FText Words = WorldBuilderObjectFacts::GetText(Facts);
	return Words.IsEmpty() ? ObjectName : FText::Join(FText::FromString(LINE_TERMINATOR), ObjectName, Words);
}
