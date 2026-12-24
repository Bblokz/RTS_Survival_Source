// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTriggerEditor.h"

/** Something odd about a line of a trigger that has all its values. */
struct FWorldBuilderLineProblem
{
	FText Text;
	// Otherwise it is advice.
	bool bIsError = false;
};

/** The part of the trigger check about variables, If/Then/Else and the unit that set a trigger off. */
namespace WorldBuilderLineCheck
{
	/** @param Place Of a line that the match looks at. */
	TArray<FWorldBuilderLineProblem> Find(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger,
	                                      const FWorldBuilderStatementPlace& Place);
}
