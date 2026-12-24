// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTriggerEditor.h"

/** Something that keeps the trigger of an objective from working. */
struct FWorldBuilderObjectiveTriggerProblem
{
	FText Text;
	bool bIsError = true;
	// The part that has it; without an index it is no line in particular.
	FWorldBuilderStatementPlace Place;
};

/** The rules that only count for triggers that decide an objective; WorldBuilderTriggerCheck calls these. */
namespace WorldBuilderObjectiveTriggerCheck
{
	/**
	 * @param Mission The mission of the map.
	 * @param Trigger Place in the list of a trigger that decides an objective.
	 * @param Possible WorldBuilderTriggers::ListPossible for the map as it is.
	 * @param Sure The same with only what is there at every difficulty.
	 * @param bIsComplete Whether every line has its values; without that nothing can be said about what is possible.
	 */
	TArray<FWorldBuilderObjectiveTriggerProblem> Find(const FWorldBuilderMission& Mission, int32 Trigger, const TArray<bool>& Possible,
	                                                  const TArray<bool>& Sure, bool bIsComplete);
	FText GetPartName(EWorldBuilderTriggerPart Part);
	/** @return The text with the part of the trigger in front of it; as it is for every other trigger. */
	FText NamePart(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatementPlace& Place, const FText& Text);
}
