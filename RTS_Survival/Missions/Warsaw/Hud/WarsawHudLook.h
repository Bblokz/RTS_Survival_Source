// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UProgressBar;
class UWidget;
class UWidgetTree;
struct FWarsawPocketRow;
struct FWarsawTruckRow;

/** @brief Colours, sizes and the bar of the mission's plate in the tactical map. */
namespace WarsawHudLook
{
	// Font points on the 1920x1080 layout. A point is 4/3 units and 1280x720 draws a unit as two thirds of a pixel, so
	// 14 points are 12 pixels there: no text may be smaller.
	constexpr int32 SmallSize = 14;
	constexpr int32 TextSize = 16;

	const FLinearColor BarBack(0.01f, 0.012f, 0.015f, 1.f);
	const FLinearColor Wheat = FLinearColor::FromSRGBColor(FColor(0xdc, 0xb2, 0x4e));
	const FLinearColor AlarmRed = FLinearColor::FromSRGBColor(FColor(0xd8, 0x4a, 0x3a));
	const FLinearColor FriendBlue = FLinearColor::FromSRGBColor(FColor(0x5f, 0xa8, 0xdc));
	const FLinearColor TrucksWhite(0.8f, 0.8f, 0.76f);
	const FLinearColor BloomPurple = FLinearColor::FromSRGBColor(FColor(0xb0, 0x74, 0xd8));
	const FLinearColor DeadGrey = FLinearColor::FromSRGBColor(FColor(0x8c, 0x8c, 0x86));

	FLinearColor GetFoodColour(const FWarsawPocketRow& Row);
	/** @return The colour of its mark in the tactical map: hungry, joined, starving or fallen. */
	FLinearColor GetPocketColour(const FWarsawPocketRow& Row);
	/** @return The colour of the words that WarsawHudModel::GetProgressText gives. */
	FLinearColor GetProgressColour(const FWarsawPocketRow& Row);
	/** @return The colour of the words that WarsawHudModel::GetTruckText gives. */
	FLinearColor GetTruckColour(const FWarsawTruckRow& Row);

	/** @param OutBar The bar inside the returned box. */
	UWidget* MakeBar(UWidgetTree& Tree, float Height, UProgressBar*& OutBar);
}
