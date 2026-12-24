// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTriggerEditor.h"
#include "WorldBuilderValidation.h"

/** A problem of one trigger, or of the whole mission because of its triggers. */
struct FWorldBuilderTriggerIssue
{
	// FWorldBuilderTrigger::Id, or INDEX_NONE for the mission.
	int32 TriggerId = INDEX_NONE;
	// Its text names the trigger.
	FWorldBuilderIssue Issue;
	// The same without the name of the trigger, for a list that shows the name itself.
	FText Short;
	// The line that has the problem; without an index it is the trigger itself.
	FWorldBuilderStatementPlace Place;
};

/** The part of the map check about triggers. */
namespace WorldBuilderTriggerCheck
{
	/**
	 * @brief Finds triggers that miss something, can never happen or run in circles, and forces and objectives that wait
	 * for such a trigger. Triggers that are off are left out.
	 * @param Document A mission or co-op map.
	 * @param Catalog Knows which objects a trigger can wait for.
	 */
	TArray<FWorldBuilderTriggerIssue> Find(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog);
	/** @param Issues Receives what Find has found. */
	void Check(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues);
}
