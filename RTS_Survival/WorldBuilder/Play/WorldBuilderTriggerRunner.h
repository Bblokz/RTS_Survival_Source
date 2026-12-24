// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Containers/StaticArray.h"
#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"

class FWorldBuilderTriggerLog;
enum class EWorldBuilderTriggerLogKind : uint8;

/** What the triggers can ask and change in a match. The tests have one without a level behind it. */
class IWorldBuilderTriggerWorld
{
public:
	virtual ~IWorldBuilderTriggerWorld() = default;

	/** @return Living soldiers and vehicles of a side in a region. */
	virtual int32 CountUnitsIn(int32 PointKey, EWorldBuilderTriggerSide Side) const = 0;
	/** @return How often a building, unit or force has come to the map; 0 before its first units are there. */
	virtual int32 CountArrivals(int32 Key) const = 0;
	/** @return What is left of a building, unit or force. */
	virtual int32 CountLiving(int32 Key) const = 0;
	/** @return FWorldBuilderObjectiveProgress::Left. */
	virtual int32 GetObjectiveLeft(int32 Objective) const = 0;
	/** @return What is in the storage; of the fullest one when the side has two players. */
	virtual int32 GetResource(EWorldBuilderTriggerResource Resource, EWorldBuilderTriggerSide Side) const = 0;
	virtual ERTSGameDifficulty GetDifficulty() const = 0;
	/** @param Owners Whose bases, as WorldBuilderFields::GetOwnerBit. @return Whether one of them is under attack. */
	virtual bool GetIsBaseAttacked(uint8 Owners) const = 0;
	/** @return Living squads and vehicles of a side, also its harvesters and trucks. */
	virtual int32 CountUnitsOf(EWorldBuilderTriggerSide Side) const { return 0; }
	/** @param UnitId One of the catalog's units. @return Living squads or vehicles of this type. */
	virtual int32 CountUnitsOfKind(EWorldBuilderTriggerSide Side, FName UnitId) const { return 0; }
	/** @return How much is left of a building, unit or force, from 0 to 100; 100 before anything of it has come. */
	virtual float GetPercentLeft(int32 Key) const { return 100.f; }
	/** @return Whether a unit of this force, or this unit, is fighting. */
	virtual bool GetIsFighting(int32 Key) const { return false; }
	/** @return Whether a side holds a supply crane in a region. */
	virtual bool GetHoldsCrane(int32 PointKey, EWorldBuilderTriggerSide Side) const { return false; }
	/** @return Whether a squad of a side is inside a building in a region. */
	virtual bool GetHasSquadInBuilding(int32 PointKey, EWorldBuilderTriggerSide Side) const { return false; }
	/** @return How much is left of the resource fields that stood in a region at the start, from 0 to 100; 100 when none stood there. */
	virtual float GetResourcesLeft(int32 PointKey) const { return 100.f; }
	/** @return Whether the buildings of a side need more energy than there is; one of two players is enough. */
	virtual bool GetIsShortOfEnergy(EWorldBuilderTriggerSide Side) const { return false; }
	/** @return How many vehicles a side has dug out in a region so far, also those that it has lost since. */
	virtual int32 CountDugOut(int32 PointKey, EWorldBuilderTriggerSide Side) const { return 0; }
	/** @return How often a side has captured something in a region so far; supply cranes do not count. */
	virtual int32 CountCaptures(int32 PointKey, EWorldBuilderTriggerSide Side) const { return 0; }
	/** @return Whether a side holds something in a region that it has captured. */
	virtual bool GetHoldsCapture(int32 PointKey, EWorldBuilderTriggerSide Side) const { return false; }
	/**
	 * @brief Does what an action asks, except for waiting and for what is about other triggers.
	 * @param Trigger Place of the trigger in the list of the map.
	 * @param Action FWorldBuilderTrigger::GetActionNumber, or INDEX_NONE for the start of an objective that stands in no list.
	 * @param Statement The action itself; nothing in it is empty, and "this objective" is the ordinary action for that
	 * objective. An order to the units just created has what Execute returned for them as its target.
	 * @return For an action that creates units or sends a force a number for these units, or INDEX_NONE when none come. It is
	 * below INDEX_NONE, so it never looks like something of the map. INDEX_NONE for every other action.
	 */
	virtual int32 Execute(int32 Trigger, int32 Action, const FWorldBuilderStatement& Statement) = 0;
	/**
	 * @brief Remembers the units or the building that an event is about, for WorldBuilderFields::Cause.
	 * @param Event The event. When it is about something that is gone once it happens, this comes before each look at it.
	 * @param Known What this has returned for the same event before, or INDEX_NONE. It then remembers what there is now;
	 * when nothing is left it keeps what it had.
	 * @return A number like that of Execute, or INDEX_NONE when the event is about no unit.
	 */
	virtual int32 NoteCause(const FWorldBuilderStatement& Event, int32 Known) { return INDEX_NONE; }
	/** Nobody asks for what NoteCause has remembered any more. */
	virtual void ForgetCause(int32 Cause) {}
	virtual void Report(const FString& Text) = 0;
};

/**
 * @brief Runs the triggers of one match. It has no clock of its own: time only passes in Advance, so the intro, a pause and
 * the end of the match hold back waits and repeats too. A trigger that still waits between its actions cannot happen
 * again before it is through, and one that repeats keeps its pause; so triggers that run each other come to rest.
 */
class FWorldBuilderTriggerRunner
{
public:
	/**
	 * @param Triggers Those of the map, in its order; the runner keeps a copy.
	 * @param World Must live as long as this.
	 * @param Seed Decides the chances.
	 * @param Variables Those of the map, with the values that they start with.
	 */
	FWorldBuilderTriggerRunner(const TArray<FWorldBuilderTrigger>& Triggers, IWorldBuilderTriggerWorld& World, int32 Seed,
	                           const TArray<FWorldBuilderVariable>& Variables = {});

	/** Only for a match from the builder, before the first Advance: writes down what happens, and starts with the trigger of its plan. */
	void Watch(const TSharedRef<FWorldBuilderTriggerLog>& Log);
	void Advance(float PassedSeconds);

	/** @return A bit for each trigger that has run, in the order of the map. */
	uint32 GetHappened() const;
	int32 GetRuns(int32 Trigger) const { return M_States.IsValidIndex(Trigger) ? M_States[Trigger].Runs : 0; }
	/** @param Id FWorldBuilderVariable::Id. @return What the variable holds now; 0 for one that is not on the map. */
	int32 GetVariable(int32 Id) const { return M_Variables.FindRef(Id); }
	/** @return Whether a part of the trigger waits between two of its actions. */
	bool GetIsWaiting(int32 Trigger, EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main) const;

private:
	/** What an event saw when it was looked at before; it happens when that changes. */
	struct FEventState
	{
		bool bWasTrue = false;
		int32 LastCount = 0;
		double NextSeconds = 0.0;
		// Of a variable: a change has made it true since the last look, even when another change has undone that.
		bool bIsReached = false;
		// IWorldBuilderTriggerWorld::NoteCause, for an event about something that will be gone.
		int32 Cause = INDEX_NONE;
	};

	/** How far the actions of one part of a trigger are. */
	struct FPartState
	{
		// While it waits: the action that comes next, and when.
		int32 NextAction = INDEX_NONE;
		double WakeSeconds = 0.0;
		// What this run has created or sent last: IWorldBuilderTriggerWorld::Execute.
		int32 JustCreated = INDEX_NONE;
		// What set this run off: IWorldBuilderTriggerWorld::NoteCause. The next run has its own.
		int32 Cause = INDEX_NONE;
	};

	struct FTriggerState
	{
		bool bIsOn = true;
		// For the trigger of an objective: whether the objective has started.
		int32 Runs = 0;
		double StartedSeconds = 0.0;
		// Whether the end of its objective has begun; the other end cannot come any more.
		bool bHasBegunEnd = false;
		TStaticArray<FPartState, static_cast<uint32>(EWorldBuilderTriggerPart::Count)> Parts;
		TArray<FEventState> Events;
		// Whether a line asks for the cause; the match does not remember it for the others.
		bool bAsksForCause = false;
		// Of the event that has just happened, until the run takes it.
		int32 Cause = INDEX_NONE;
		// Whether this trigger counts things that happen once, such as "a bunker is destroyed"; then each gets its own run.
		bool bCounts = false;
		// The causes of the runs that are still to come for such events, INDEX_NONE for one without a cause.
		TArray<int32> Owed;
	};

	/** Why a trigger runs. */
	enum class ERunReason : uint8
	{
		Event,
		// An event that happens once; the pause does not make it wait, because it would be lost.
		Owed,
		// Another trigger runs it: that also works while it is off, and is worth a line in the log when not.
		Called,
		// The match starts with it, whatever its conditions are.
		Chosen
	};

	/** Goes on with every trigger whose wait is over. */
	void ContinueWaiting();
	/** Looks at every event of a trigger, so that each remembers what it saw. @return Whether one of them happens now. */
	bool LookAtEvents(int32 Trigger);
	/** @return Whether the event happens now; then the trigger has its cause when it asks for one. */
	bool LookAtEvent(FTriggerState& State, int32 Event, const FWorldBuilderStatement& Statement);
	bool GetHappens(const FWorldBuilderStatement& Event, FEventState& State) const;
	/** @return Whether what the event is about is the case at the moment. */
	bool GetIsCase(const FWorldBuilderStatement& Event) const;
	/** @return Whether a target has come and less of it is left than the statement says. */
	bool GetIsWeakened(const FWorldBuilderStatement& Statement) const;
	/** @param Cause What set the trigger off, or INDEX_NONE. */
	bool GetIsTrue(const FWorldBuilderStatement& Condition, int32 Cause);
	bool GetIsFact(const FWorldBuilderStatement& Condition);
	bool GetDoConditionsHold(int32 Trigger, EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main);
	/** @param Conditions Those that are off do not count; without any other the answer is yes. */
	bool GetDoHold(TConstArrayView<FWorldBuilderStatement> Conditions, bool bNeedsAll, int32 Cause);
	FPartState& GetPart(int32 Trigger, EWorldBuilderTriggerPart Part) { return M_States[Trigger].Parts[static_cast<int32>(Part)]; }
	/** Starts the objective of a trigger, and looks from then on whether it is completed or fails. */
	void AdvanceObjective(int32 Trigger);
	/** @return Whether the objective of the trigger is open by now. */
	bool TryStartObjective(int32 Trigger);
	/** @return Whether this end has begun. */
	bool TryEndObjective(int32 Trigger, EWorldBuilderTriggerPart Part);
	void TryRun(int32 Trigger, ERunReason Reason);
	/** Runs a trigger once for each event that it still has to count, as far as its waits allow. */
	void RunOwed(int32 Trigger);
	void RunCalls();
	/** In the first look: runs the trigger that the player wants to start with. */
	void RunChosen();
	/** Writes a line for the builder; does nothing in other matches. */
	void Note(EWorldBuilderTriggerLogKind Kind, int32 Trigger, int32 Condition = INDEX_NONE) const;
	void BeginActions(int32 Trigger, EWorldBuilderTriggerPart Part);
	/** Runs the actions from the next one up to a wait or the end. */
	void RunActions(int32 Trigger, EWorldBuilderTriggerPart Part);
	void RunAction(int32 Trigger, EWorldBuilderTriggerPart Part, int32 Action);
	/**
	 * @param Mark Line of an If, or of the Else that ends the actions of Then.
	 * @return The line that comes next; always below this one, so no list can go round in circles.
	 */
	int32 PassMark(const TArray<FWorldBuilderStatement>& Actions, int32 Mark, int32 Cause);
	/** Forgets what a run was about, once it is through. */
	void DropCause(int32& Cause);
	/** Gives a variable a new value, and looks which events that makes true. */
	void SetVariable(int32 Id, int64 Value);
	/** Hands an action to the match, and remembers the units that it brings. */
	void Execute(int32 Trigger, EWorldBuilderTriggerPart Part, int32 Action);
	void TurnOn(int32 Trigger);
	/** Lets the events of a trigger begin to look; what is the case already counts as new. */
	void ResetEvents(int32 Trigger);
	int32 FindTrigger(int32 Id) const;

	TArray<FWorldBuilderTrigger> M_Triggers;
	TArray<FTriggerState> M_States;
	// By FWorldBuilderVariable::Id.
	TMap<int32, int32> M_Variables;
	IWorldBuilderTriggerWorld& M_World;
	FRandomStream M_Random;
	// Triggers that others run, first come first served.
	TArray<int32> M_Calls;
	// Null in a normal match.
	TSharedPtr<FWorldBuilderTriggerLog> M_Log;
	// Of the conditions that were asked last: the first one that was false.
	int32 M_FirstFalse = INDEX_NONE;
	double M_Seconds = 0.0;
	int32 M_RunsInThisLook = 0;
	bool bM_HasStarted = false;
	bool bM_HasReportedLoop = false;
};
