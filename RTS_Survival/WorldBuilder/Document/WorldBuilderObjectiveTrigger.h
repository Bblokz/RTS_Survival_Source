// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTrigger.h"

struct FWorldBuilderMission;

/**
 * @brief The rules of triggers that decide an objective (EWorldBuilderObjectiveKind::ByTrigger): what may stand where in
 * them, when they are ready for a match, and what their special actions mean.
 */
namespace WorldBuilderObjectiveTriggers
{
	/** @return Whether the kind only exists in the trigger of an objective, because it is about "this objective". */
	bool GetIsSpecial(EWorldBuilderStatementKind Kind);
	/** @return Whether a statement of this kind may stand in this part of the trigger; every other trigger has only the first part. */
	bool GetIsAllowed(const FWorldBuilderTrigger& Trigger, EWorldBuilderTriggerPart Part, EWorldBuilderStatementKind Kind);
	/** @return The action that the Complete or the Fail part cannot do without. */
	EWorldBuilderStatementKind GetDecidingAction(EWorldBuilderTriggerPart Part);
	/**
	 * @return Whether a match looks at the Complete or the Fail part: it needs a condition and its deciding action. Without
	 * conditions an objective would be over as soon as it starts. The action does not count in an If/Then/Else: the part
	 * runs only once, so the objective could stay open forever.
	 */
	bool GetIsReady(const FWorldBuilderTrigger& Trigger, EWorldBuilderTriggerPart Part);
	/**
	 * @param Triggers Those of the map.
	 * @param Trigger One that decides an objective.
	 * @return Whether it starts its objective without the action "Start an objective" of another trigger. When there is
	 * such an action the trigger only starts it with conditions of its own.
	 */
	bool GetStartsItself(const TArray<FWorldBuilderTrigger>& Triggers, const FWorldBuilderTrigger& Trigger);

	/** @return Place in the list of the trigger that decides the objective, or INDEX_NONE; also one that is off. */
	int32 FindIndexFor(const FWorldBuilderMission& Mission, int32 Objective);
	const FWorldBuilderTrigger* FindFor(const FWorldBuilderMission& Mission, int32 Objective);

	/** @return A new trigger for an objective: it sets the present title, and only misses when the objective is completed. */
	FWorldBuilderTrigger Make(const FWorldBuilderMission& Mission, int32 Objective);
	/** @return Place of an objective that still needs a trigger; adds one when there is none, or returns INDEX_NONE without room. */
	int32 TakeFreeObjective(FWorldBuilderMission& Mission);

	/** @return What the match shows as the title when the objective starts: its trigger can decide that. */
	FString GetTitle(const FWorldBuilderMission& Mission, int32 Objective);
	/** @return The text below the title when the objective starts, or nothing: then the game writes one itself. */
	FString GetDescription(const FWorldBuilderMission& Mission, int32 Objective);
	/**
	 * @brief Turns an action about "this objective" into the ordinary one with that objective in it. The PC of a co-op guest
	 * reads the actions from its own copy of the map, so both PCs need this.
	 * @return Every other statement as it is.
	 */
	FWorldBuilderStatement Resolve(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement);

	/**
	 * @brief Takes out what cannot be: statements where they are not allowed, parts that the trigger does not have, and a
	 * second trigger for the same objective. Call it once the whole mission is there.
	 */
	void KeepRight(FWorldBuilderMission& Mission);
}
