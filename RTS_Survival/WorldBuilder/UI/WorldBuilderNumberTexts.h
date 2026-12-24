// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** The longest time that two boxes for minutes and seconds can hold. */
namespace WorldBuilderTimeLimits
{
	inline constexpr int32 SecondsPerMinute = 60;
	inline constexpr int32 MaxMinutesInBox = 99;
	inline constexpr int32 MaxSecondsInBox = 59;
	inline constexpr int32 LongestSeconds = MaxMinutesInBox * SecondsPerMinute + MaxSecondsInBox;
}

/** What the player types into the boxes beside the sliders. */
namespace WorldBuilderNumberTexts
{
	/** @return The whole number in the text, or nothing when there is anything else in it. */
	TOptional<int32> ParseWhole(const FString& Text);
	/** The same, for numbers that can be below zero. */
	TOptional<int32> ParseSigned(const FString& Text);
	/** @return The time in seconds, or nothing when one of the two is no number. An empty box counts as 0 beside a filled one. */
	TOptional<int32> ParseTime(const FString& Minutes, const FString& Seconds);
	int32 GetMinutesPart(int32 WholeSeconds);
	int32 GetSecondsPart(int32 WholeSeconds);
	/** @return For the box of the seconds, which always shows two digits. */
	FString FormatSecondsPart(int32 WholeSeconds);
}
