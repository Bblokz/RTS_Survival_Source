// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"

class URichTextBlock;
class UTextBlock;
class UWidgetTree;
enum class ERTSResourceType : uint8;
struct FRTSSellQuote;

/**
 * Look of the sell mode widgets: the HUD's small-panel plates and text colours (the placement panel's set), with the
 * amber of the sell button and the sell outline as the accent.
 */
namespace SellModeUIStyle
{
	const TCHAR* const PanelPlatePath = TEXT("/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/"
		"Instances/MI9_Custom_ThinPanel_32x32_u_n.MI9_Custom_ThinPanel_32x32_u_n");
	const TCHAR* const KeyCapPlatePath = TEXT("/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/"
		"Instances/MI9_Custom_ResourceCounter_32x32_u_n.MI9_Custom_ResourceCounter_32x32_u_n");
	const TCHAR* const WearTexturePath = TEXT("/Game/RTS_Survival/Textures/GameUI/PlacementPanel/"
		"T_PlacementPanel_Wear.T_PlacementPanel_Wear");
	// The size the slice instances were made for (their MI9_<name>_<W>x<H> name).
	const FVector2D PlateBrushSize(32.f, 32.f);
	// Pixels of the wear texture kept unstretched at each edge; Slate measures box margins in texture pixels.
	constexpr float WearSlicePixels = 40.f;
	const FVector2D WearTexturePixels(264.f, 232.f);

	const FLinearColor TextColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ECE8DC")));
	const FLinearColor MutedTextColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("9FA09A")));
	// Amber of the sell button's glass (glass_buttons.py 'Sell') and of the sell outline.
	const FLinearColor AccentColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("F5B347")));
	const FLinearColor WarningColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("E07A5F")));
	const FLinearColor GrooveColor(0.0024f, 0.0027f, 0.003f, 1.f);
	const FVector2D TextShadowOffset(1.f, 1.f);
	const FLinearColor TextShadowColor(0.f, 0.f, 0.f, 0.8f);
	const FName BoldTypeface(TEXT("Bold"));
	const FName RegularTypeface(TEXT("Regular"));

	FSlateBrush MakePlateBrush(const TCHAR* const MaterialPath);
	FSlateBrush MakeWearBrush();
	// A plain quad of this size, tinted by the image's colour (grooves, lamps, the backdrop).
	FSlateBrush MakeSolidBrush(const FVector2D& Size);
	FSlateFontInfo MakeFont(const int32 FontSize, const FName Typeface, const int32 LetterSpacing = 0);
	UTextBlock* MakeText(UWidgetTree& WidgetTree, const int32 FontSize, const FName Typeface, const FLinearColor& Color,
	                     const int32 LetterSpacing = 0);

	/**
	 * @brief Gives a rich text block the HUD cost display's resource styles and icons (DT_Resources_RichText and
	 * ResourceImage_Decorator), so sell amounts read like every price in the game. Call before it is first shown.
	 */
	void ConfigureResourceRichText(URichTextBlock& RichText);

	/** @return "<img id=Radixite/> +112   <img id=Metal/> +45": the HUD's resource icons and amount style. */
	FString MakeResourceAmountsRichText(const TMap<ERTSResourceType, int32>& Amounts, const bool bAsLoss);

	/** @return "120 Radixite, 40 Metal" in plain words, for warning lines. */
	FString MakeResourceAmountsPlainText(const TMap<ERTSResourceType, int32>& Amounts);

	/** @return Why it cannot be sold, or what the sale costs on top of the price: storage that is full, stock lost. */
	TArray<FText> MakeQuoteWarnings(const FRTSSellQuote& Quote);

	/** @return "75% of its price, 2 expansions included, training refunded". */
	FText MakeQuoteDetail(const FRTSSellQuote& Quote);
}
