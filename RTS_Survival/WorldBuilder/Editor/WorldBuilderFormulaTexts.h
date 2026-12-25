// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

class UWorldBuilderCatalog;
struct FWorldBuilderDocument;
struct FWorldBuilderTrigger;

/** Numbers that are worked out in the match, as the player reads them: "(Wave + 1) × 2". */
namespace WorldBuilderFormulaTexts
{
	/** @return The sign of an operation for its button, such as "×". */
	FText GetSign(EWorldBuilderOperation Operation);
	/** @return What the operation does, for those whose sign does not say it. */
	FText GetHint(EWorldBuilderOperation Operation);
	/** @return Where one step gets its number, such as "units of the enemy". */
	FText GetSource(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderStatement& Source,
	                const FWorldBuilderTrigger* Trigger);
	/** @return All steps of a field. The match works from left to right, so brackets show what comes first. */
	FText Get(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderStatement& Statement,
	          EWorldBuilderField Field, const FWorldBuilderTrigger* Trigger);
}
