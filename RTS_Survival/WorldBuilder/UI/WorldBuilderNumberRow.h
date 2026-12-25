// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UPanelWidget;
class UWorldBuilderField;
struct FWorldBuilderParts;

/** A slider with boxes beside it in which the player can type the value. */
struct FWorldBuilderNumberSetup
{
	FText Label;
	// What can be typed.
	float Min = 0.f;
	float Max = 1.f;
	// The slider ends here when the useful values are only a part of the possible ones; 0 for Max.
	float SliderMax = 0.f;
	// The slider begins here when it is not 0.
	float SliderMin = 0.f;
	// Of the slider; typed values are taken as they are.
	float Step = 1.f;
	float Value = 0.f;
	// Two boxes, minutes and seconds, instead of one.
	bool bIsTime = false;
	// What one unit of the value is in the boxes: 60 for a time in minutes, 100 for a part of one that shows as percent.
	float BoxScale = 1.f;
	// Behind the box, such as "%".
	FText Unit;
	// Words for special values, such as "endless" for 0; empty text for the others. Can be left out.
	TFunction<FText(float)> Word;
	// Lets the player calculate the number instead: a small button behind the boxes. Can be left out.
	TFunction<void()> Calculate;
	// Runs on every change; the flag is true for the last one of a movement and for typed values.
	TFunction<void(float, bool)> Action;
};

/** The control for every time and amount of the mission panels and of the trigger screen. */
namespace WorldBuilderNumberRow
{
	inline constexpr float MinutesScale = 60.f;
	inline constexpr float PercentScale = 100.f;

	/**
	 * @brief Adds the label, the slider and the boxes. They follow each other. A typed value counts after Enter or when the
	 * player clicks elsewhere; what is no number, and Escape, bring the old one back.
	 * @return The first box, for the keyboard.
	 */
	UWorldBuilderField* Add(const FWorldBuilderParts& Parts, UPanelWidget& Body, const FWorldBuilderNumberSetup& Setup);
	/** @return Whether the player types in one of these boxes below the widget; a new panel would take it away. */
	bool GetIsTyping(UPanelWidget& Body);
}
