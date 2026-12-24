// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderNumberTexts.h"

TOptional<int32> WorldBuilderNumberTexts::ParseWhole(const FString& Text)
{
	// Longer numbers do not fit in 32 bits; every limit is far below this one.
	constexpr int32 MostDigits = 9;
	constexpr int32 Largest = 999999999;
	const FString Trimmed = Text.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return {};
	}
	for (const TCHAR Letter : Trimmed)
	{
		if (Letter < TEXT('0') || Letter > TEXT('9'))
		{
			return {};
		}
	}
	return Trimmed.Len() > MostDigits ? Largest : FCString::Atoi(*Trimmed);
}

TOptional<int32> WorldBuilderNumberTexts::ParseSigned(const FString& Text)
{
	const FString Trimmed = Text.TrimStartAndEnd();
	if (not Trimmed.StartsWith(TEXT("-")))
	{
		return ParseWhole(Trimmed);
	}
	const TOptional<int32> Below = ParseWhole(Trimmed.RightChop(1));
	return Below.IsSet() ? TOptional<int32>(-Below.GetValue()) : Below;
}

TOptional<int32> WorldBuilderNumberTexts::ParseTime(const FString& Minutes, const FString& Seconds)
{
	using namespace WorldBuilderTimeLimits;
	const bool bHasMinutes = not Minutes.TrimStartAndEnd().IsEmpty();
	const bool bHasSeconds = not Seconds.TrimStartAndEnd().IsEmpty();
	const TOptional<int32> WholeMinutes = bHasMinutes ? ParseWhole(Minutes) : TOptional<int32>(0);
	const TOptional<int32> WholeSeconds = bHasSeconds ? ParseWhole(Seconds) : TOptional<int32>(0);
	if ((not bHasMinutes && not bHasSeconds) || not WholeMinutes.IsSet() || not WholeSeconds.IsSet())
	{
		return {};
	}
	return FMath::Min(WholeMinutes.GetValue(), MaxMinutesInBox) * SecondsPerMinute
		+ FMath::Min(WholeSeconds.GetValue(), MaxSecondsInBox);
}

int32 WorldBuilderNumberTexts::GetMinutesPart(const int32 WholeSeconds)
{
	return WholeSeconds / WorldBuilderTimeLimits::SecondsPerMinute;
}

int32 WorldBuilderNumberTexts::GetSecondsPart(const int32 WholeSeconds)
{
	return WholeSeconds % WorldBuilderTimeLimits::SecondsPerMinute;
}

FString WorldBuilderNumberTexts::FormatSecondsPart(const int32 WholeSeconds)
{
	return FString::Printf(TEXT("%02d"), GetSecondsPart(WholeSeconds));
}
