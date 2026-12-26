// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTriggerIndex.h"

struct FWorldBuilderMission;

/**
 * @brief Works out what the triggers of a map can do at all: one can wait for an objective that only another one starts, or have
 * an action below a loop that never ends. What it calls impossible never happens in a match; the rest may still not happen.
 */
class FWorldBuilderPossibility
{
public:
	/**
	 * @param Index Of the same mission, or of one that only differs in what the triggers wait for.
	 * @param Difficulty Asks about matches at this one; without it a trigger that needs any difficulty can happen.
	 * The mission and the index must outlive this.
	 */
	FWorldBuilderPossibility(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index,
	                         const TOptional<ERTSGameDifficulty>& Difficulty = {});
	/** @param Possible What GetList gave before. */
	FWorldBuilderPossibility(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index, const TArray<bool>& Possible);

	/** @return WorldBuilderTriggers::ListPossible. */
	const TArray<bool>& GetList() const { return M_Possible; }
	/** @return Whether a trigger can get to this action for this key: FWorldBuilderTriggerIndex::FindCauses. */
	bool GetIsCausedBy(EWorldBuilderStatementKind Action, int32 Key) const;
	/** @return Whether an objective starts at once or by a trigger that can happen. */
	bool GetCanObjectiveStart(int32 Objective) const;
	/** @return Whether an objective can be completed, or else lost. */
	bool GetCanObjectiveEnd(int32 Objective, bool bIsDone) const;

private:
	using EPart = EWorldBuilderTriggerPart;

	/** Asks this of every trigger, and again of those that had asked about a trigger that found more. */
	void FindAll(TFunctionRef<bool(int32 Place)> FindMoreOf);
	/** Looks again at what was not possible yet for one trigger. @return Whether something of it is possible now. */
	bool FindMore(int32 Place);
	/** Looks again at the actions of one trigger that did not have their turn yet. @return Whether one of them can have it now. */
	bool FindReached(int32 Place);
	/** @return Which action it is. */
	static FIntVector GetIdOf(const FWorldBuilderTriggerIndex::FCause& Cause);
	/** Everything that one trigger can know about another goes through here. */
	bool GetIsPartPossible(int32 Trigger, EPart Part) const;
	/** @return Whether a force that triggers hold back is sent by one that can happen; others need nobody. */
	bool GetCanForceCome(int32 GroupKey) const;
	bool GetIsTriggerPossible(int32 Id) const;

	/** @param bIsCalled Whether another trigger runs this one, so that no event has set it off. */
	bool GetIsPossible(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement, bool bIsCalled = false) const;
	/** @return Whether a statement can be true, by what it is about. */
	bool GetIsFactPossible(const FWorldBuilderStatement& Statement) const;
	/** @return Whether one of the events of the trigger with this number can come. */
	bool GetCanEventCome(const FWorldBuilderTrigger& Trigger, int32 EventId) const;
	bool GetCanHold(const FWorldBuilderTrigger& Trigger, TConstArrayView<FWorldBuilderStatement> Conditions, bool bNeedsAll,
	                bool bIsCalled = false) const;
	/** @return Whether conditions are true in every match at the difficulty. */
	bool GetSurelyHold(TConstArrayView<FWorldBuilderStatement> Conditions, bool bNeedsAll) const;

	/** @return Whether the objective that the trigger decides can start. */
	bool GetCanStartOwnObjective(const FWorldBuilderTrigger& Trigger) const;
	bool GetCanHappen(const FWorldBuilderTrigger& Trigger) const;
	/** @param Place Of the trigger in the list. @return Whether one of the two ends of its objective can come. */
	bool GetCanBranchHappen(int32 Place, EPart Part) const;

	/**
	 * @param Within A block around the line, or INDEX_NONE for the whole list.
	 * @return Whether the actions can come as far as this line, when they run or when the match is in that block.
	 */
	bool GetCanReach(const FWorldBuilderTrigger& Trigger, const TArray<FWorldBuilderStatement>& Actions, int32 Line, int32 Within) const;
	/** @return Whether the match can get to an action that leaves this loop. */
	bool GetIsLeft(const FWorldBuilderTrigger& Trigger, const TArray<FWorldBuilderStatement>& Actions, int32 Loop) const;
	/** @return Whether the match can get past a wait or a loop. */
	bool GetCanPass(const FWorldBuilderTrigger& Trigger, const TArray<FWorldBuilderStatement>& Actions, int32 Opener) const;
	/** @return Whether the actions of a block that has the line can run, when the match comes to the block. */
	bool GetCanEnter(const FWorldBuilderTrigger& Trigger, const TArray<FWorldBuilderStatement>& Actions, int32 Opener, int32 Line) const;

	const FWorldBuilderMission& M_Mission;
	const FWorldBuilderTriggerIndex& M_Index;
	TOptional<ERTSGameDifficulty> M_Difficulty;
	TArray<bool> M_Possible;
	// The actions below or in a block that can have their turn.
	TSet<FIntVector> M_Reached;
	// Only while FindAll works: the place of the trigger that it looks at, and which triggers have asked about each.
	int32 M_Asker = INDEX_NONE;
	mutable TArray<TSet<int32>> M_Askers;
};
