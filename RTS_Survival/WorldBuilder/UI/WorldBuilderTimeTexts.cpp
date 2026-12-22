// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTimeTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMissionPanels"

FText WorldBuilderTimeTexts::FormatMinutes(const float Value)
{
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(1);
	return FText::Format(LOCTEXT("Minutes", "{0} min"), FText::AsNumber(Value, &Options));
}

float WorldBuilderTimeTexts::RoundMinutes(const float Value)
{
	constexpr float Step = 0.5f;
	return FMath::RoundToFloat(Value / Step) * Step;
}

#undef LOCTEXT_NAMESPACE
