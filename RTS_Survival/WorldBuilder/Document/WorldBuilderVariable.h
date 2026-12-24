// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderTrigger;

namespace WorldBuilderVariableLimits
{
	inline constexpr int32 MaxVariables = 30;
	inline constexpr int32 MaxNameLength = 30;
	// Both ways from zero, on the map and in the match: with its sign it just fits in a number box.
	inline constexpr int32 MaxValue = 99999;
}

/** A whole number with a name that the triggers of a map can change and look at. Every match begins with its start value. */
struct FWorldBuilderVariable
{
	// Unique among the variables of the map; statements name the variable by it.
	int32 Id = INDEX_NONE;
	FString Name;
	int32 Start = 0;

	bool operator==(const FWorldBuilderVariable& Other) const;
};

namespace WorldBuilderVariables
{
	const FWorldBuilderVariable* Find(const TArray<FWorldBuilderVariable>& Variables, int32 Id);
	/** @return The smallest number that no variable has as its id. */
	int32 GetFreeId(const TArray<FWorldBuilderVariable>& Variables);
	/**
	 * @brief Makes a name fit to stand between brackets in a text.
	 * @param Id The variable that gets the name, or INDEX_NONE for a new one.
	 * @return The wanted name, with a number behind it when another variable has it already. Never empty.
	 */
	FString MakeName(const TArray<FWorldBuilderVariable>& Variables, const FString& Wanted, int32 Id);
	/** @return The value as far as a variable can hold it. */
	int32 KeepWithinLimits(int64 Value);
	/** @return Whether a statement of the trigger, or a text in it, names the variable. */
	bool GetIsUsedBy(const FWorldBuilderTrigger& Trigger, int32 Id);
	/** Reads or writes the variables of a map; fails the archive when a file holds something impossible. */
	void Serialize(FArchive& Archive, TArray<FWorldBuilderVariable>& Variables);
}
