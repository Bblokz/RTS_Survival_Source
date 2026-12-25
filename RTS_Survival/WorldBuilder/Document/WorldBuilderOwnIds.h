// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderStatement;
struct FWorldBuilderTrigger;

/**
 * The numbers by which the lines of a trigger name each other: an event that a condition asks about, and an action whose units
 * another line uses. A line has none in its EventId until it is needed, so maps without such lines stay as older games know them.
 */
namespace WorldBuilderOwnIds
{
	/** @return Whether other lines of the trigger can name this one. */
	bool GetHasOwn(const FWorldBuilderStatement& Statement);
	/**
	 * @param Statement One of the lines of the trigger itself, not a copy.
	 * @return Its number, or the one that Give will give it; INDEX_NONE for a line that has none.
	 */
	int32 Get(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement);
	/** @return Whether the line names another line of its trigger by its number. */
	bool GetNamesOwn(const FWorldBuilderStatement& Statement);
	/** Gives every line the number that Get tells. */
	void Give(FWorldBuilderTrigger& Trigger);
	/** @return The line with this number, or null. */
	const FWorldBuilderStatement* Find(const FWorldBuilderTrigger& Trigger, int32 Id, bool bIsEvent);
	/**
	 * @brief Gives lines that go into a trigger numbers that nothing in it has. Lines that name each other still do.
	 * @param bIsFromElsewhere They come from another trigger, so what else they name there is something different here.
	 */
	void Renew(TArray<FWorldBuilderStatement>& Lines, const FWorldBuilderTrigger& Trigger, bool bIsFromElsewhere);
	/** Empties what names a line that is gone, and lets no two lines have the same number. */
	void ForgetMissing(FWorldBuilderTrigger& Trigger);
	/** Empties what copied lines name that is neither one of them nor still in the trigger that they came from. */
	void ForgetMissing(TArray<FWorldBuilderStatement>& Lines, const FWorldBuilderTrigger& Trigger);
}
