// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

class UWorldBuilderCatalog;
struct FWorldBuilderDocument;
struct FWorldBuilderMission;
struct FWorldBuilderTrigger;

/** Something of the map that a field of a trigger can name. */
struct FWorldBuilderTriggerChoice
{
	// What the field holds: a key, a place in the list of objectives or the id of a trigger.
	int32 Key = INDEX_NONE;
	FText Name;
	// How a sentence says it when it does not begin with it; empty when that is the same.
	FText NameInLine;
	// Empty for what nobody owns.
	FText Owner;
	// Unset for what has no place on the map.
	TOptional<FVector2D> Place;
};

/** What the map offers for the fields of its triggers, and what those things are called. */
namespace WorldBuilderTriggerChoices
{
	/**
	 * @return Everything on the map that fits a field of the type Key, in the order of the map. The unit that sets a trigger
	 * off is not in it: GetOffersCause.
	 */
	TArray<FWorldBuilderTriggerChoice> List(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                        EWorldBuilderField Field);
	/** @return Whether a line of this kind in this trigger can name the unit that set it off, with WorldBuilderFields::Cause. */
	bool GetOffersCause(const FWorldBuilderTrigger& Trigger, EWorldBuilderStatementKind Kind, EWorldBuilderField Field);
	/** @return Whether this thing is on the map and the field can name it. */
	bool GetFits(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, EWorldBuilderField Field, int32 Key);
	/** @return The thing with its name and place; empty when it is not on the map. */
	FWorldBuilderTriggerChoice Get(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                               EWorldBuilderField Field, int32 Key);
	/** @return The type of a force with a number, so the player can tell the forces of one type apart. */
	FText GetGroupName(const FWorldBuilderMission& Mission, int32 Key);
	/** @return The name of a trigger, or words for one without a name. */
	FText GetTriggerName(const FWorldBuilderMission& Mission, int32 Id);
}
