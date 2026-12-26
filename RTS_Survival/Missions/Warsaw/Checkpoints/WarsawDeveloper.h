// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AWarsawDirector;

/**
 * @brief The skip-forward commands of Ger_Warschau (console: Warsaw). Each one runs through the same rules and parts
 * as play, so the map looks as if it had happened. Used by the console and by the headless map test.
 * @note Does nothing in a shipping build.
 */
namespace WarsawDeveloper
{
	/**
	 * @brief Runs one command.
	 * @param Words The command without its prefix and its arguments, for example {"Food", "Brewery", "20"}.
	 * @return What happened, or what the command needs.
	 */
	RTS_SURVIVAL_API FString Run(AWarsawDirector& Director, const TArray<FString>& Words);

	/** @return The whole mission state in one line of key=value pairs; checkpoint tests compare it. */
	RTS_SURVIVAL_API FString Describe(const AWarsawDirector& Director);
}
