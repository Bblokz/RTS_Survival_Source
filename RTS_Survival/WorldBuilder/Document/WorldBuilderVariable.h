// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

enum class EWorldBuilderField : uint8;
struct FWorldBuilderTrigger;

namespace WorldBuilderVariableLimits
{
	inline constexpr int32 MaxVariables = 512;
	inline constexpr int32 MaxNameLength = 30;
	// Both ways from zero, on the map and in the match: with its sign it just fits in a number box.
	inline constexpr int32 MaxValue = 99999;
	inline constexpr int32 MaxTextLength = 60;
}

/** What a variable holds. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderVariableType : uint8
{
	// A whole number; the only one of older games.
	Number,
	YesNo,
	Text,
	// A place on the map.
	Point,
	// A unit, building or force.
	Unit,
	// Stands still at zero when a match begins; actions start it.
	Timer,
	Count
};

/** Something with a name that the triggers of a map can change and look at. Every match begins with its start value. */
struct FWorldBuilderVariable
{
	// Unique among the variables of the map; statements name the variable by it.
	int32 Id = INDEX_NONE;
	FString Name;
	// Never changes: the lines that use the variable count on it.
	EWorldBuilderVariableType Type = EWorldBuilderVariableType::Number;
	// Number; for YesNo 1 means yes.
	int32 Start = 0;
	FString StartText;
	// Point and Unit: something of the map, or INDEX_NONE when it is empty at the start.
	int32 StartKey = INDEX_NONE;

	/** @return Whether it holds nothing when a match begins. */
	bool GetStartsEmpty() const;

	bool operator==(const FWorldBuilderVariable& Other) const;
};

namespace WorldBuilderVariables
{
	const FWorldBuilderVariable* Find(const TArray<FWorldBuilderVariable>& Variables, int32 Id);
	/** @return Whether a field of a statement can name a variable of this type. */
	bool GetFits(EWorldBuilderField Field, EWorldBuilderVariableType Type);
	/** @return Whether a field for a place or for units can take what a variable of this type holds. */
	bool GetGives(EWorldBuilderField Field, EWorldBuilderVariableType Type);
	/** @return What a new variable for the field is, or Count when it is no field for a variable. */
	EWorldBuilderVariableType GetTypeFor(EWorldBuilderField Field);
	/** @return "yes" or "no". */
	FString GetYesNo(bool bIsYes);
	/** @return Minutes and seconds, as "2:05". */
	FString GetClock(int32 Seconds);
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
