// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UPanelWidget;
class UWorldBuilderButton;
class UWrapBox;
struct FWorldBuilderParts;

/** What the tool panels of the builder share: how they write numbers and lay out their buttons. */
namespace WorldBuilderPanelParts
{
	inline constexpr float TileGap = 6.f;
	inline constexpr float SmallTileGap = 5.f;

	FText FormatMetres(float Value);
	FText FormatPercent(float Value);
	FText FormatDegrees(float Value);

	/** Lays buttons out in rows of equal width. */
	void AddButtonGrid(const FWorldBuilderParts& Parts, UPanelWidget& Body, const TArray<UWorldBuilderButton*>& Buttons,
	                   int32 PerRow = 3);
	/** Tiles beside each other, on as many lines as they need. */
	UWrapBox* AddTileBox(const FWorldBuilderParts& Parts, UPanelWidget& Body, float Gap = TileGap);
}
