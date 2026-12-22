// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** Minutes on the sliders of the panels. */
namespace WorldBuilderTimeTexts
{
	FText FormatMinutes(float Value);
	/** Half minutes are fine enough, and they read well. */
	float RoundMinutes(float Value);
}
