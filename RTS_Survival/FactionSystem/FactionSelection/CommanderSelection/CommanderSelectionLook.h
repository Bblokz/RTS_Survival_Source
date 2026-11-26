// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityTier.h"

#include "CommanderSelectionLook.generated.h"

class UTexture2D;

/** Colours of the worn steel and cream commander screen (owner pick A2, 2026-11-26): no cyan anywhere. */
namespace CommanderSelectionColors
{
	// Selection brackets, lit lamps, the selected commander's name and the lit PREVIEW hint.
	const FLinearColor Cream = FLinearColor(FColor(230, 223, 200));
	const FLinearColor EntryText = FLinearColor(FColor(196, 193, 182));
	const FLinearColor PanelTitle = FLinearColor(FColor(214, 209, 194));
	const FLinearColor HintText = FLinearColor(FColor(142, 143, 136));
	const FLinearColor AbilityTitle = FLinearColor(FColor(226, 222, 210));
	const FLinearColor AbilityDescription = FLinearColor(FColor(188, 185, 174));
	const FLinearColor CommanderDescription = FLinearColor(FColor(221, 217, 204));
	const FLinearColor TierNumeral = FLinearColor(FColor(217, 212, 196));
}

/**
 * @brief The baked worn-plate art of the commander select screen (Source/Tools/CommanderSelectionUI): the menu builds
 * it once and hands it to its entries and kit rows, which copy the brushes they draw.
 */
USTRUCT()
struct FCommanderSelectionLook
{
	GENERATED_BODY()

	/**
	 * @brief Loads every texture by name from /Game/RTS_Survival/Textures/GameUI/CommanderSelection.
	 * @param OutMissingTextures Receives the path of each texture that did not load; those draw as dark plates.
	 */
	void Build(TArray<FString>& OutMissingTextures);

	/** One of the four worn row plates by entry index, so neighbouring commanders are scratched differently. */
	const FButtonStyle& GetEntryStyle(const int32 EntryIndex) const;

	/** One of the four worn kit row plates by slot index; without a preview the row does not light up on hover. */
	FButtonStyle GetAbilityRowStyle(const int32 SlotIndex, const bool bCanPreview) const;

	/** Steel tier tag with the tier's colour stripe; grey stripe while the ability has no template. */
	const FSlateBrush& GetTierTag(const EGlobalAbilityTier Tier, const bool bHasTemplate) const;

	UPROPERTY()
	FSlateBrush TitlePlate;

	UPROPERTY()
	FSlateBrush NamePlate;

	UPROPERTY()
	FSlateBrush DescriptionWell;

	// Plate, rim, engraved header rule and the recessed list well in one image per side column.
	UPROPERTY()
	FSlateBrush CommanderPanel;

	UPROPERTY()
	FSlateBrush KitPanel;

	UPROPERTY()
	FSlateBrush PortraitFrame;

	UPROPERTY()
	FSlateBrush PortraitShade;

	UPROPERTY()
	FSlateBrush ThumbFrame;

	UPROPERTY()
	FSlateBrush Lamp;

	UPROPERTY()
	FButtonStyle BackButton;

	// Same plate as BACK with both rim lamps lit.
	UPROPERTY()
	FButtonStyle ConfirmButton;

	UPROPERTY()
	FButtonStyle EntrySelected;

	UPROPERTY()
	FScrollBarStyle ScrollBar;

private:
	UPROPERTY()
	TArray<FButtonStyle> M_EntryStyles;

	UPROPERTY()
	TArray<FButtonStyle> M_AbilityRowStyles;

	// Index 0 is the no-template tag, then tier I to IV.
	UPROPERTY()
	TArray<FSlateBrush> M_TierTags;

	UPROPERTY()
	FButtonStyle M_FallbackButtonStyle;

	UPROPERTY()
	FSlateBrush M_FallbackBrush;

	void Build_Panels(TArray<FString>& OutMissingTextures);
	void Build_Buttons(TArray<FString>& OutMissingTextures);
	void Build_Rows(TArray<FString>& OutMissingTextures);
	void Build_TierTagsAndScrollBar(TArray<FString>& OutMissingTextures);

	static FSlateBrush MakeImageBrush(UTexture2D* Texture, const FVector2D& DrawSize);
	static FSlateBrush MakeBoxBrush(UTexture2D* Texture, const FVector2D& DrawSize, const FMargin& SliceUnits);
	static FButtonStyle MakeButtonStyle(const FSlateBrush& Normal, const FSlateBrush& Hovered, const FSlateBrush& Pressed);
};
