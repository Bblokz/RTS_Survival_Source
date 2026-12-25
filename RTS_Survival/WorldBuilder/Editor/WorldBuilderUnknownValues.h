// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

class UWorldBuilderCatalog;
struct FWorldBuilderDocument;
struct FWorldBuilderTrigger;

/**
 * What a line does when the match does not know a value that it names: the event that set the trigger off does not give it, or
 * the units never came. An action takes something else then, or is skipped.
 */
namespace WorldBuilderUnknownValues
{
	/**
	 * @param Statement One of the lines of the trigger itself, not a copy.
	 * @return The fields for what the action takes instead (EWorldBuilderField::ElsePlace and the others), for each kind of value
	 * that can be unknown.
	 */
	TArray<EWorldBuilderField> ListElseFields(const FWorldBuilderDocument& Document, const FWorldBuilderTrigger& Trigger,
	                                          const FWorldBuilderStatement& Statement);
	/** @return When the value is unknown, such as "Not known when 10:00 have passed"; empty when it is always known. */
	FText Explain(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderTrigger& Trigger,
	              const FWorldBuilderStatement& Statement, int32 Key, bool bIsPlace);
	/** @return When the match skips the action, or when a condition is never true; empty when that does not happen. */
	FText ExplainLine(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderTrigger& Trigger,
	                  const FWorldBuilderStatement& Statement);
	/** Empties what the action would take instead of a value that it does not name any more. */
	void ForgetUnused(FWorldBuilderStatement& Statement);
}
