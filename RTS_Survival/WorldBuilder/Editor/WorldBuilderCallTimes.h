// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"

/** When the actions of a trigger run other triggers, as far as the waits between them tell. */
namespace WorldBuilderCallTimes
{
	// Of a trigger that is never through.
	inline constexpr double Endless = TNumericLimits<double>::Max();

	/** How long the actions of a trigger take, and when they run others, in seconds after its start. */
	struct FTimes
	{
		// The latest call of each other trigger, by its id. A wait that only the match knows counts as the longest pause.
		TMap<int32, double> LastCalls;
		// With all waits as long as they can be, or Endless.
		double Longest = 0.0;
		// With only what the match waits for sure, or Endless.
		double Shortest = 0.0;
	};

	FTimes Find(const TArray<FWorldBuilderStatement>& Actions);

	/**
	 * @param Line An action "Run a trigger".
	 * @param BusySeconds How long the other trigger cannot run again after a run.
	 * @param bIsItself Whether the actions are those of the other trigger, so that it runs from their start on.
	 * @return Whether the other trigger surely skips the call at least once, because one above it, or of the round before, has just run it.
	 */
	bool GetIsSkipped(const TArray<FWorldBuilderStatement>& Actions, int32 Line, double BusySeconds, bool bIsItself);
}
