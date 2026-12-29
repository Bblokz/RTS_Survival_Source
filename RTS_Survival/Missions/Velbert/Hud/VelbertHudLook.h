// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UProgressBar;
class UWidget;
class UWidgetTree;
enum class EVelbertDummy : uint8;
enum class EVelbertForecast : uint8;
enum class EVelbertRingHolder : uint8;
enum class EVelbertTone : uint8;

/** @brief Colours, sizes and the bar of the control panel in the tactical map. */
namespace VelbertHudLook
{
	// Font points on the 1920x1080 layout. A point is 4/3 units and 1280x720 draws a unit as two thirds of a pixel, so
	// 14 points are 12 pixels there: no text may be smaller.
	constexpr int32 SmallSize = 14;
	constexpr int32 TextSize = 16;

	const FLinearColor TitleColour(0.86f, 0.93f, 0.96f);
	const FLinearColor NoteColour(0.68f, 0.75f, 0.79f);
	const FLinearColor BarBack(0.01f, 0.012f, 0.015f, 1.f);
	const FLinearColor LampYellow = FLinearColor::FromSRGBColor(FColor(0xdc, 0xb2, 0x4e));
	const FLinearColor AlarmRed = FLinearColor::FromSRGBColor(FColor(0xd8, 0x4a, 0x3a));
	const FLinearColor SafeBlue = FLinearColor::FromSRGBColor(FColor(0x5f, 0xa8, 0xdc));
	const FLinearColor DeadGrey = FLinearColor::FromSRGBColor(FColor(0x8c, 0x8c, 0x86));

	/** @return The colour of a ring and its name in the tactical map. */
	FLinearColor GetToneColour(EVelbertTone Tone);
	FLinearColor GetDummyColour(EVelbertDummy Dummy);
	FLinearColor GetRingColour(EVelbertRingHolder Holder);
	/** @param bIsWorkshop The guns would take the real workshop. */
	FLinearColor GetForecastColour(EVelbertForecast Forecast, bool bIsWorkshop);

	/** @param OutBar The bar inside the returned box. */
	UWidget* MakeBar(UWidgetTree& Tree, float Height, UProgressBar*& OutBar);
}
