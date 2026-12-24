// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTimeTexts.h"

#include "WorldBuilderNumberTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMissionPanels"

FText WorldBuilderTimeTexts::FormatMinutes(const float Value)
{
	return FormatSeconds(FMath::RoundToInt32(Value * WorldBuilderTimeLimits::SecondsPerMinute));
}

FText WorldBuilderTimeTexts::FormatSeconds(const int32 Seconds)
{
	using namespace WorldBuilderNumberTexts;
	if (Seconds < WorldBuilderTimeLimits::SecondsPerMinute)
	{
		return FText::Format(LOCTEXT("Seconds", "{0} s"), Seconds);
	}
	const bool bIsWhole = GetSecondsPart(Seconds) == 0;
	const FString Minutes = FString::FromInt(GetMinutesPart(Seconds));
	return FText::Format(LOCTEXT("Minutes", "{0} min"),
	                     FText::FromString(bIsWhole ? Minutes : Minutes + TEXT(":") + FormatSecondsPart(Seconds)));
}

#undef LOCTEXT_NAMESPACE
