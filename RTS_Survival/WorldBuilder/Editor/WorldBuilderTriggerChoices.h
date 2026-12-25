// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

class UWorldBuilderCatalog;
struct FWorldBuilderDocument;
struct FWorldBuilderMission;
struct FWorldBuilderStatementPlace;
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
	 * @return Everything on the map that fits a field of the type Key, in the order of the map. What only the match knows is
	 * not in it: ListOfMatch.
	 * @param Trigger The one with the line; only its own events can be named. Null when the field names no event.
	 */
	TArray<FWorldBuilderTriggerChoice> List(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                        EWorldBuilderField Field, const FWorldBuilderTrigger* Trigger = nullptr);
	/**
	 * @brief The values of the events, of the actions above a line, and of the variables of the map.
	 * @param Place Of the line, or where it is about to go.
	 * @param Kind Of the line.
	 * @return Those that fit the field; none when a line of this kind cannot name such a thing.
	 */
	TArray<FWorldBuilderTriggerChoice> ListOfMatch(const FWorldBuilderDocument& Document, const FWorldBuilderTrigger& Trigger,
	                                               const FWorldBuilderStatementPlace& Place, EWorldBuilderStatementKind Kind,
	                                               EWorldBuilderField Field);
	/** @return Whether an action above this one has a place, so that this one can use the same: EWorldBuilderPlaceKind::SameAsBefore. */
	bool GetOffersSamePlace(const TArray<FWorldBuilderStatement>& Actions, int32 Line);
	/**
	 * @param Trigger The one with the line, which knows its own events and actions; null for any trigger.
	 * @return Whether this thing is on the map, or in the trigger, and the field can name it.
	 */
	bool GetFits(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, EWorldBuilderField Field, int32 Key,
	             const FWorldBuilderTrigger* Trigger = nullptr);
	/** @return The thing with its name and place; empty when it does not fit. */
	FWorldBuilderTriggerChoice Get(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                               EWorldBuilderField Field, int32 Key, const FWorldBuilderTrigger* Trigger = nullptr);
	/** @return The type of a force with a number, so the player can tell the forces of one type apart. */
	FText GetGroupName(const FWorldBuilderMission& Mission, int32 Key);
	/** @return The name of a trigger, or words for one without a name. */
	FText GetTriggerName(const FWorldBuilderMission& Mission, int32 Id);
	FText GetTriggerName(const FWorldBuilderTrigger& Trigger);
}
