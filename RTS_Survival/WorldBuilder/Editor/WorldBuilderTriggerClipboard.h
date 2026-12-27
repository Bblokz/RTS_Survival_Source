// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"

struct FWorldBuilderDocument;

/**
 * @brief What was copied last on the trigger screen: a whole trigger or some lines. UWorldBuilderSession keeps it, so it
 * survives a test match and the opening of another map. Keys mean nothing on another map: there everything that named a
 * thing of the old map is empty, and only variables find their way back, by name.
 */
class FWorldBuilderTriggerClipboard
{
public:
	/** Tells on which map the player works from now on. A map that is loaded again counts as another one: its keys are new. */
	void EnterMap(const TSharedRef<FWorldBuilderDocument>& Map);
	void Take(const FWorldBuilderTrigger& Trigger, const FWorldBuilderMission& Mission);
	/** @param TriggerId The trigger with the lines. */
	void Take(const TArray<FWorldBuilderStatement>& Lines, const FWorldBuilderMission& Mission, int32 TriggerId);

	bool GetIsEmpty() const { return not M_Trigger.IsSet() && M_Lines.IsEmpty(); }
	/** Unset when lines were copied last. */
	const TOptional<FWorldBuilderTrigger>& GetTrigger() const { return M_Trigger; }
	const TArray<FWorldBuilderStatement>& GetLines() const { return M_Lines; }
	bool GetIsFromOtherMap() const { return bM_IsFromOtherMap; }
	/** @return Whether lines were copied from this trigger, so that they can still name its events and actions. */
	bool GetIsFrom(const FWorldBuilderTrigger& Trigger) const { return not bM_IsFromOtherMap && Trigger.Id == M_LinesOf; }

	/**
	 * @brief Keeps the copy on its objectives when one was added or taken away, because they are named by their place in the
	 * list, and lets go of deleted variables and triggers. Call it after every change of the map, also between two of them: a
	 * new variable or trigger can get the number of a deleted one.
	 */
	void Follow(const FWorldBuilderMission& Mission);

	/**
	 * @brief Lets a copy that came from another map name the variables of this one: those with the same name, or else new ones.
	 * @param Present The variables of this map.
	 * @param Pasted What is about to be pasted; without room for a variable its value is empty.
	 * @return The variables that this map still needs; none for a copy of this map.
	 */
	TArray<FWorldBuilderVariable> FitVariables(const TArray<FWorldBuilderVariable>& Present, FWorldBuilderTrigger& Pasted);
	TArray<FWorldBuilderVariable> FitVariables(const TArray<FWorldBuilderVariable>& Present, TArray<FWorldBuilderStatement>& Pasted);

private:
	void Remember(const FWorldBuilderMission& Mission);
	/** Empties every name of a thing on the map that the copy came from, except its variables. */
	void ForgetMap();
	/** Empties the names of variables and triggers that are not there any more. */
	void ForgetDeleted(const FWorldBuilderMission& Mission);
	/** Empties what copied lines say about other lines of their trigger that are not there any more. */
	void ForgetDeletedLines(const FWorldBuilderMission& Mission);
	/** @return The trigger that was copied, or INDEX_NONE for lines. One that names itself means its copy after pasting. */
	int32 GetOwnId() const { return M_Trigger.IsSet() ? M_Trigger->Id : INDEX_NONE; }
	void ForEachLine(TFunctionRef<void(FWorldBuilderStatement&)> Visitor);
	TArray<FWorldBuilderVariable> FitLines(const TArray<FWorldBuilderVariable>& Present, const TArray<FWorldBuilderStatement*>& Lines);
	/** @return The id that an earlier copy of the same map gave this variable here, or INDEX_NONE when it is not there any more. */
	int32 FindBrought(const TArray<FWorldBuilderVariable>& Variables, const FWorldBuilderVariable& Old) const;

	// Only one of the two is set.
	TOptional<FWorldBuilderTrigger> M_Trigger;
	TArray<FWorldBuilderStatement> M_Lines;
	// The trigger with the lines, while it is there.
	int32 M_LinesOf = INDEX_NONE;
	// Those of the map that the copy came from; what it names are their places and ids.
	TArray<FWorldBuilderObjective> M_Objectives;
	TArray<FWorldBuilderVariable> M_Variables;
	TWeakPtr<FWorldBuilderDocument> M_Map;
	// The map that the copy came from.
	TWeakPtr<FWorldBuilderDocument> M_From;

	/** A variable that a copy from another map needed here; it can have another name, and the next copy means the same one. */
	struct FBrought
	{
		TWeakPtr<FWorldBuilderDocument> From;
		TWeakPtr<FWorldBuilderDocument> To;
		int32 OldId = INDEX_NONE;
		// After the variable is deleted, another one can get its number.
		FString OldName;
		int32 NewId = INDEX_NONE;
		FString NewName;
	};
	TArray<FBrought> M_Brought;
	/** The player can give a variable that came along another name here, or take it away. */
	void FollowBrought(const TArray<FWorldBuilderVariable>& Variables);
	bool bM_IsFromOtherMap = false;
};
