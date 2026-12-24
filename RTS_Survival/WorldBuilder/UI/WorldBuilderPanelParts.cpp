// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPanelParts.h"

#include "Blueprint/WidgetTree.h"
#include "Components/WrapBox.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderPanelParts"

FText WorldBuilderPanelParts::FormatMetres(const float Value)
{
	return FText::Format(LOCTEXT("Metres", "{0} m"), FMath::RoundToInt32(Value));
}

FText WorldBuilderPanelParts::FormatPercent(const float Value)
{
	return FText::AsPercent(Value);
}

FText WorldBuilderPanelParts::FormatDegrees(const float Value)
{
	return FText::Format(LOCTEXT("Degrees", "{0}°"), FMath::RoundToInt32(Value));
}

void WorldBuilderPanelParts::AddButtonGrid(const FWorldBuilderParts& Parts, UPanelWidget& Body,
                                           const TArray<UWorldBuilderButton*>& Buttons, const int32 PerRow)
{
	for (int32 First = 0; First < Buttons.Num(); First += PerRow)
	{
		const int32 Count = FMath::Min(PerRow, Buttons.Num() - First);
		Parts.AddButtonRow(Body, TArray<UWorldBuilderButton*>(Buttons.GetData() + First, Count));
	}
}

UWrapBox* WorldBuilderPanelParts::AddTileBox(const FWorldBuilderParts& Parts, UPanelWidget& Body, const float Gap)
{
	UWrapBox* const Tiles = Parts.Tree.ConstructWidget<UWrapBox>();
	Tiles->SetInnerSlotPadding(FVector2D(Gap));
	Parts.AddSpaced(Body, *Tiles, TileGap);
	return Tiles;
}

#undef LOCTEXT_NAMESPACE
