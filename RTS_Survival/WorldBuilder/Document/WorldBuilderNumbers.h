// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderStatement.h"

struct FWorldBuilderFieldInfo;

/**
 * Numbers that are worked out when a line runs instead of written down in it, such as "Wave x 2 + 1". Any number of an
 * event, condition or action can be one. FWorldBuilderStatement::Numbers has the steps; each gets its own number from a
 * source, which is a statement of the role Number.
 */
namespace WorldBuilderNumbers
{
	// Of one number; more do not fit in the sentence of a line.
	inline constexpr int32 MaxSteps = 6;

	/** @return Whether the statement has such a number at all, so that it can be worked out. */
	bool GetCanCalculate(EWorldBuilderStatementKind Kind, EWorldBuilderField Field);
	bool GetIsCalculated(const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** @return The places in FWorldBuilderStatement::Numbers of the steps of a field, in their order. */
	TArray<int32> ListSteps(const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** @return Whether every source of the steps of a field has all that it needs. */
	bool GetIsComplete(const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** Adds a step behind those of the field. @return Its place in the list, or INDEX_NONE when there is no room. */
	int32 Add(FWorldBuilderStatement& Statement, EWorldBuilderField Field, const FWorldBuilderNumberStep& Step);
	/** Writes the number down again. */
	void Forget(FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** Takes out steps that the statement cannot have, and brings the others within their limits. */
	void KeepWithinLimits(FWorldBuilderStatement& Statement);

	/** @return The fields that are calculated, in the order of their first steps. */
	TArray<EWorldBuilderField> ListFields(const FWorldBuilderStatement& Statement);
	/** @return The number of each of ListFields. @param Filled The same statement after Fill. */
	TArray<float> ListResults(const FWorldBuilderStatement& Statement, const FWorldBuilderStatement& Filled);
	/** @return The same as Fill, with numbers that ListResults has listed on another PC. */
	FWorldBuilderStatement FillResults(const FWorldBuilderStatement& Statement, const TArray<float>& Results);

	/** @return What an operation makes of two numbers. Dividing by nothing changes nothing. */
	double Work(double Before, EWorldBuilderOperation Operation, double Number);
	/**
	 * @return Whether an action would bring, give or take nothing, because its number was worked out as 0 or less. A number that the
	 * player writes down is always more.
	 */
	bool GetIsForNothing(const FWorldBuilderStatement& Filled);
	/**
	 * @brief Works out every number of a statement.
	 * @param GetNumber Asks the match for the number of a source.
	 * @return The statement as if the player had written the numbers down, each within the limits of its field.
	 */
	FWorldBuilderStatement Fill(const FWorldBuilderStatement& Statement, TFunctionRef<double(const FWorldBuilderStatement& Source)> GetNumber);
}
