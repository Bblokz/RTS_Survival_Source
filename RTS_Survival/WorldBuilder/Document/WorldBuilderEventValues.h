// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderStatement.h"

struct FWorldBuilderMission;
struct FWorldBuilderTrigger;

/** Something that an event knows once it has happened, or that an action has brought, for the fields of the lines that come after it. */
struct FWorldBuilderEventValue
{
	// What a field holds that names it: WorldBuilderFields::Cause, Attacker or GetKeyOfMade.
	int32 Key = INDEX_NONE;
	// For fields that name a place; otherwise a unit, building or force.
	bool bIsPlace = false;
	// "Attacked building".
	FText Name;
	// How a sentence says it when it does not begin with it: "the attacked building".
	FText NameInLine;
};

/** Which values each event gives, and what a trigger can count on. */
namespace WorldBuilderEventValues
{
	/** @return What an event of this kind gives, in the order in which the editor shows it; empty for most events. */
	const TArray<FWorldBuilderEventValue>& List(EWorldBuilderStatementKind Event);
	/** @return The same for one event; the training of a unit gives something else before the unit is there. */
	const TArray<FWorldBuilderEventValue>& ListOfEvent(const FWorldBuilderStatement& Event);
	/**
	 * @return What the events of a trigger give, each value once. When different kinds of events have a unit, the first two are
	 * "the unit that set this off" and its place, whichever of the events it was: WorldBuilderFields::Cause.
	 */
	TArray<FWorldBuilderEventValue> ListOf(const FWorldBuilderTrigger& Trigger);
	/** @return What one action of the trigger gives, once it has brought its units; empty for other actions. */
	TArray<FWorldBuilderEventValue> ListOfAction(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Action);
	/** @return What all actions of the trigger give. */
	TArray<FWorldBuilderEventValue> ListMade(const FWorldBuilderTrigger& Trigger);
	/**
	 * @return What a line can use: the values of the events, and of the actions above it that can have run by then.
	 * @param Line Its place in the list for its role and part.
	 */
	TArray<FWorldBuilderEventValue> ListFor(const FWorldBuilderTrigger& Trigger, EWorldBuilderStatementRole Role,
	                                        EWorldBuilderTriggerPart Part, int32 Line);
	/** @return Whether a field can name a value: a place in one for places, a unit in one for units. */
	bool GetFits(EWorldBuilderField Field, const FWorldBuilderEventValue& Value);
	/** @return Whether an event of this kind gives the value with this key, as a place or as a unit. */
	bool GetGives(EWorldBuilderStatementKind Event, int32 Key, bool bIsPlace);
	/**
	 * @return The value as its trigger calls it. Without a trigger, or when several events can be meant by
	 * WorldBuilderFields::Cause, it has a general name.
	 */
	FWorldBuilderEventValue Describe(const FWorldBuilderTrigger* Trigger, int32 Key, bool bIsPlace);
	/** @return The first value of the events that fits a field, or INDEX_NONE. */
	int32 FindFirst(const FWorldBuilderTrigger& Trigger, EWorldBuilderField Field);
	/** @return The enabled events of the trigger, by their place, that do not give the value. */
	TArray<int32> ListEventsWithout(const FWorldBuilderTrigger& Trigger, int32 Key, bool bIsPlace);
	/** @return Whether another trigger runs this one; then there is no event. */
	bool GetIsRunByOther(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger);
	/**
	 * @return Whether the match can get to a line of the trigger without this value.
	 * @param User The line itself, not a copy; an action under Then always has the units of the one above it. Null for any line.
	 */
	bool GetCanBeUnknown(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger, int32 Key, bool bIsPlace,
	                     const FWorldBuilderStatement* User = nullptr);
	/** Calls the visitor for each value of an event, action or variable that a line names, also in its text, but not in what it does instead. */
	void ForEachIn(const FWorldBuilderStatement& Statement, TFunctionRef<void(int32 Key, bool bIsPlace)> Visitor);
	/** @return Whether the line names the value anywhere, also as what it takes instead. */
	bool GetUses(const FWorldBuilderStatement& Statement, int32 Key, bool bIsPlace);
	/** @return How many conditions and actions use the value. */
	int32 CountUses(const FWorldBuilderTrigger& Trigger, int32 Key, bool bIsPlace);
}
