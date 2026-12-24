// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** Times in the panels and in the lines of triggers. */
namespace WorldBuilderTimeTexts
{
	/** @return Such as "5 min", "5:30 min" or "45 s". */
	FText FormatMinutes(float Value);
	FText FormatSeconds(int32 Seconds);
}
