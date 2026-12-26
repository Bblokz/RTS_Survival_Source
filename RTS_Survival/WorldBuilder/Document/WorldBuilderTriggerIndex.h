// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTrigger.h"

struct FWorldBuilderMission;

/**
 * @brief Knows which triggers act on what. A look through every line of the map for each question is too slow for a map with
 * thousands of triggers, so whoever has many questions makes one of these first. It does not see later changes of the map.
 */
class FWorldBuilderTriggerIndex
{
public:
	/** A part of a trigger with an action that the match looks at. */
	struct FCause
	{
		// Place of the trigger in the list of the map.
		int32 Trigger = INDEX_NONE;
		EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main;
		// Of the action in its list.
		int32 Line = INDEX_NONE;
		// No If, wait for conditions or loop comes before it.
		bool bIsAlwaysReached = false;
	};

	explicit FWorldBuilderTriggerIndex(const FWorldBuilderMission& Mission);

	/** @return The actions of a trigger that name a key and stand below or in a block, so that they may never have their turn. */
	TConstArrayView<FCause> GetHidden(const int32 Trigger) const
	{
		const TArray<FCause>* const Hidden = M_Hidden.Find(Trigger);
		return Hidden ? TConstArrayView<FCause>(*Hidden) : TConstArrayView<FCause>();
	}

	// The key of actions that name nothing, such as winning the match, and of marks at a target that only the match knows.
	static constexpr int32 AnyKey = 0;

	/**
	 * @param Action Sends a force, runs or turns on a trigger, starts, completes or fails an objective (also "this" one), changes a variable, starts or
	 * shows a timer, shows the countdown, plays music, or marks a target.
	 * @param Key The force, trigger, objective, variable or target, or AnyKey.
	 * @return Who does that, in the order of the map.
	 */
	TConstArrayView<FCause> FindCauses(EWorldBuilderStatementKind Action, int32 Key) const;
	/** @return Whether an action gives a variable of yes or no this value. */
	bool GetSetsSwitch(int32 VariableId, EWorldBuilderSwitch Value) const;
	/** @return The ids of the triggers that wait for this one to run. */
	TConstArrayView<int32> FindListeners(int32 TriggerId) const;
	/** @param Id FWorldBuilderTrigger::Id. @return Its place in the list, or INDEX_NONE. */
	int32 FindTrigger(int32 Id) const;
	/** @return Place of the trigger that decides the objective, or INDEX_NONE; also one that is off. */
	int32 FindDecider(int32 Objective) const;
	/** @return WorldBuilderObjectiveTriggers::GetStartsItself for a trigger of this map. */
	bool GetStartsItself(const FWorldBuilderTrigger& Trigger) const;

private:
	void AddCauses(const FWorldBuilderTrigger& Trigger, int32 Place, EWorldBuilderTriggerPart Part);

	TMap<TPair<EWorldBuilderStatementKind, int32>, TArray<FCause>> M_Causes;
	// By place of the trigger.
	TMap<int32, TArray<FCause>> M_Hidden;
	TSet<TPair<int32, EWorldBuilderSwitch>> M_Switches;
	TMap<int32, TArray<int32>> M_Listeners;
	TMap<int32, int32> M_Places;
	TMap<int32, int32> M_Deciders;
};
