// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Containers/StaticArray.h"
#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"
#include "WorldBuilderLogLimit.h"
#include "WorldBuilderShownTimer.h"

class FWorldBuilderTriggerLog;
enum class EWorldBuilderTriggerLogKind : uint8;

/** How far the units are that an action has brought. */
enum class EWorldBuilderUnitsState : uint8
{
	// Some are still on their way, or have not finished loading.
	Coming,
	// They can do what actions ask; some may be lost already.
	Ready,
	// None has come, and none will.
	Nobody
};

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
	/** @return How many squads and vehicles in a region fit a search, or on the whole map for INDEX_NONE; its own region does not count. */
	virtual int32 CountMatching(int32 PointKey, const FWorldBuilderPlace& Search) const { return 0; }
	/** @return A number like that of NoteCause for each unit that CountMatching counts. */
	virtual TArray<int32> HoldMatching(int32 PointKey, const FWorldBuilderPlace& Search) { return {}; }
	/**
	 * @brief Tells how often an event about any unit, or about what the players do, has happened since the look before.
	 * @param bNotes Whether the trigger asks what it was about.
	 * @return For each time a number like that of NoteCause, or INDEX_NONE when it was about nothing or nobody asks.
	 */
	virtual TArray<int32> ListHappened(const FWorldBuilderStatement& Event, bool bNotes) { return {}; }
	/** @param Units Something of the map, or a number like that of Execute. @return Whether one of them fits a search, also its side. */
	virtual bool GetDoesFit(int32 Units, const FWorldBuilderPlace& Search) const { return false; }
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
	 * @return For an action that creates units, sends a force or remembers units or a place a number for these, or INDEX_NONE when none come. It is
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
	/**
	 * @brief Remembers the units that an action has brought, for the lines below it: WorldBuilderFields::GetKeyOfMade.
	 * @param Units What Execute has returned for that action.
	 * @return A number like that of NoteCause.
	 */
	virtual int32 HoldMade(int32 Units) { return Units; }
	/** @param Units What HoldMade has returned. */
	virtual EWorldBuilderUnitsState GetStateOf(int32 Units) const { return EWorldBuilderUnitsState::Ready; }
	/** Nobody asks for what NoteCause or HoldMade has remembered any more, or for the units or place that a variable held. */
	virtual void ForgetCause(int32 Cause) {}
	/** @param Cause What NoteCause has returned. @return A number for who attacked it, or INDEX_NONE when nobody knows. */
	virtual int32 GetAttackerOf(int32 Cause) const { return INDEX_NONE; }
	/** @param Key Something of the map, or a number like that of Execute. @return Its name for a text, or nothing. */
	virtual TOptional<FString> GetNameOf(int32 Key) const { return {}; }
	/** @return Whether the map has a point or region with this key; its name and place never change. */
	virtual bool GetIsPoint(int32 Key) const { return Key > 0; }
	/** What stands for each mark in the text of the action that Execute gets next. */
	virtual void SetWords(const TArray<FString>& Words) {}
	/** The actions of a part begin from the top. */
	virtual void NoteBegin(int32 Trigger, EWorldBuilderTriggerPart Part) {}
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

	/** @return How many of the triggers have run, however often each did. */
	int32 CountHappened() const;
	int32 GetRuns(int32 Trigger) const { return M_States.IsValidIndex(Trigger) ? M_States[Trigger].Runs : 0; }
	int32 GetSkipped(int32 Trigger) const { return M_States.IsValidIndex(Trigger) ? M_States[Trigger].Skipped : 0; }
	/** @param Id FWorldBuilderVariable::Id. @return What the variable holds now; 0 for one that is not on the map. */
	int32 GetVariable(int32 Id) const { return M_Variables.FindRef(Id); }
	/** @param Id Of a variable for texts. @return What it holds now; empty for another one. */
	FString GetText(const int32 Id) const { return M_Texts.FindRef(Id); }
	/** @return Whether a part of the trigger waits between two of its actions. */
	bool GetIsWaiting(int32 Trigger, EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main) const;
	/** @return The timers that an action has put on the screen and that run or are paused, in that order. */
	TArray<FWorldBuilderShownTimer> ListShownTimers() const;

private:
	/** A loop that a run is in. */
	struct FLoop
	{
		// Of its first line.
		int32 Line = INDEX_NONE;
		// 1 in the first one.
		int32 Round = 0;
		// Of RepeatTimes.
		int32 Rounds = 0;
		// Of RepeatForUnits: IWorldBuilderTriggerWorld::HoldMatching, those that are still to come and the one of this round.
		TArray<int32> Units;
		int32 Unit = INDEX_NONE;
	};

	/** A variable that is a timer. */
	struct FTimerState
	{
		EWorldBuilderTimerState State = EWorldBuilderTimerState::Stopped;
		bool bRepeats = false;
		// That it was started with.
		double Length = 0.0;
		double Left = 0.0;
		double Passed = 0.0;
		// How often it has reached zero.
		int32 Ends = 0;
	};

	/** A timer on the screen; it is only seen while the timer is not stopped. */
	struct FTimerClock
	{
		int32 Id = INDEX_NONE;
		FString Title;
		EWorldBuilderTimerPart Part = EWorldBuilderTimerPart::Left;
	};

	/** What only a run knows: what set it off, and what its actions have brought. No event when another trigger runs it. */
	struct FOrigin
	{
		// IWorldBuilderTriggerWorld::NoteCause, or INDEX_NONE for an event that is about no unit.
		int32 Cause = INDEX_NONE;
		// Place of the event in its list. When several happen at once, the first one that is about something.
		int32 Event = INDEX_NONE;
		// Count for none.
		EWorldBuilderStatementKind Kind = EWorldBuilderStatementKind::Count;
		// The numbers of all events that happened at that moment, as far as a condition names them.
		TArray<int32> Ids;
		// By the number of the action: IWorldBuilderTriggerWorld::HoldMade.
		TMap<int32, int32> Made;
		// Those that the run is in, the innermost last.
		TArray<FLoop> Loops;
		// Whether the last wait for conditions ended because its longest time was over.
		bool bWaitRanOut = false;
		// Whether one of the events of that moment comes by the clock, so that the pause of the trigger does not count.
		bool bIsByClock = false;
	};

	/** What an event saw when it was looked at before; it happens when that changes. */
	struct FEventState
	{
		bool bWasTrue = false;
		int32 LastCount = 0;
		// How many times more than once it has happened since the last look.
		int32 More = 0;
		// Of a variable: a change has made it true since the last look, even when another change has undone that.
		bool bIsReached = false;
		// IWorldBuilderTriggerWorld::NoteCause, for an event about something that will be gone.
		int32 Cause = INDEX_NONE;
		// Whether a number of the event is worked out anew at each look.
		bool bIsCalculated = false;
		// The time from which the next interval counts: when the trigger was turned on, or when it last happened.
		double SinceSeconds = 0.0;
		// How often it has happened: only then its random numbers change.
		int32 Draws = 0;
	};

	/** How far the actions of one part of a trigger are. */
	struct FPartState
	{
		// While it waits: the action that comes next, and when.
		int32 NextAction = INDEX_NONE;
		double WakeSeconds = 0.0;
		// Whether it waits for the clock, and not for units or conditions.
		bool bWaitsForClock = false;
		// The time from which its next wait counts. A look comes a little after the end of a wait; without this a loop with a wait
		// would lose that time in each round.
		double FromSeconds = 0.0;
		// What this run has created or sent last: IWorldBuilderTriggerWorld::Execute.
		int32 JustCreated = INDEX_NONE;
		// Of a wait for conditions: its line, when it began and how long it may take, if there is such a time.
		int32 WaitLine = INDEX_NONE;
		double WaitBegan = 0.0;
		double WaitSeconds = 0.0;
		bool bWaitHasEnd = false;
		// Of all its loops in this look.
		int32 Rounds = 0;
		// The next run has its own.
		FOrigin Origin;
	};

	struct FTriggerState
	{
		bool bIsOn = true;
		// For the trigger of an objective: whether the objective has started.
		int32 Runs = 0;
		// Actions that did not run because the match did not know a value.
		int32 Skipped = 0;
		double StartedSeconds = 0.0;
		// Whether the end of its objective has begun; the other end cannot come any more.
		bool bHasBegunEnd = false;
		TStaticArray<FPartState, static_cast<uint32>(EWorldBuilderTriggerPart::Count)> Parts;
		TArray<FEventState> Events;
		// Whether a line asks for the cause; the match does not remember it for the others.
		bool bAsksForCause = false;
		// Of the event that has just happened, until the run takes it.
		FOrigin Origin;
		// Whether this trigger counts things that happen once, such as "a bunker is destroyed"; then each gets its own run.
		bool bCounts = false;
		// Of the runs that are still to come for such events, and for those about any unit.
		TArray<FOrigin> Owed;
	};

	/** An event that waits for the value of a variable. */
	struct FWatched
	{
		int32 Trigger = INDEX_NONE;
		int32 Event = INDEX_NONE;
	};

	/** What a line asks the match about units; for thousands of triggers the same question comes again and again. */
	struct FQuestion
	{
		EWorldBuilderStatementKind Kind = EWorldBuilderStatementKind::UnitsEnter;
		int32 PointKey = INDEX_NONE;
		EWorldBuilderTriggerSide Side = EWorldBuilderTriggerSide::Players;
		FName UnitId;

		bool operator==(const FQuestion& Other) const = default;

		friend uint32 GetTypeHash(const FQuestion& Question)
		{
			const uint32 Place = HashCombine(GetTypeHash(Question.Kind), GetTypeHash(Question.PointKey));
			return HashCombine(Place, HashCombine(GetTypeHash(Question.Side), GetTypeHash(Question.UnitId)));
		}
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

	/** @return When a wait that should have ended at this time counts as over: at most one look ago. */
	double GetEndOfWait(double Seconds) const { return FMath::Clamp(Seconds, M_Seconds - M_LookSeconds, M_Seconds); }
	/** Goes on with every trigger whose wait is over. */
	void ContinueWaiting();
	/** Looks at every event of a trigger, so that each remembers what it saw. @return Whether one of them happens now. */
	bool LookAtEvents(int32 Trigger);
	/** @return Whether the event happens now; then the trigger has its cause when it asks for one. */
	bool LookAtEvent(FTriggerState& State, int32 Event, const FWorldBuilderStatement& Statement);
	/** Gives what makes the trigger run now a run of its own later, so that something else of the same moment can make it run now. */
	static void OweOrigin(FTriggerState& State);
	/** @return What a run of its own needs to know for an event that happens now. */
	FOrigin NoteOrigin(const FTriggerState& State, int32 Event, const FWorldBuilderStatement& Statement);
	/** Runs a trigger whose events have just happened; again for each that did so several times since the last look. */
	void RunForEvents(int32 Trigger);
	/** Lets the trigger run once for each time that such an event has happened. */
	void OweEach(FTriggerState& State, int32 Event, const FWorldBuilderStatement& Statement);
	bool GetHappens(const FWorldBuilderStatement& Event, FEventState& State) const;
	/** @return Whether what the event is about is the case at the moment. */
	bool GetIsCase(const FWorldBuilderStatement& Event) const;
	/** @return Whether a target has come and less of it is left than the statement says. */
	bool GetIsWeakened(const FWorldBuilderStatement& Statement) const;
	bool GetIsTrue(const FWorldBuilderStatement& Condition, const FOrigin& Origin);
	bool GetIsFact(const FWorldBuilderStatement& Condition);
	bool GetDoConditionsHold(int32 Trigger, EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main);
	/** @param Conditions Those that are off do not count; without any other the answer is yes. */
	bool GetDoHold(TConstArrayView<FWorldBuilderStatement> Conditions, bool bNeedsAll, const FOrigin& Origin);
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
	/** Only so many runs can wait for the one before. */
	void LimitOwed(FTriggerState& State);
	/**
	 * Runs another trigger now, before the next action. One that is still busy gets its turn at the end of the look.
	 * @param FromSeconds The moment that the calling one has come to, so that waits and timers of both go together.
	 */
	void Call(int32 Trigger, double FromSeconds);
	void RunCalls();
	/** In the first look: runs the trigger that the player wants to start with. */
	void RunChosen();
	/** Writes a line for the builder; does nothing in other matches. */
	void Note(EWorldBuilderTriggerLogKind Kind, int32 Trigger, int32 Statement = INDEX_NONE) const;
	void BeginActions(int32 Trigger, EWorldBuilderTriggerPart Part);
	/** @return Whether the line itself asks for units that are still on their way. */
	bool GetNeedsComing(const FWorldBuilderStatement& Line, const FOrigin& Origin) const;
	/**
	 * @return Whether an action, or a condition of an If, asks for units that are not ready. The run then waits, so that what comes
	 * below it stays in order.
	 */
	bool GetWaitsForUnits(const TArray<FWorldBuilderStatement>& Actions, int32 Line, const FOrigin& Origin) const;
	/** Runs the actions from the next one up to a wait or the end. */
	void RunActions(int32 Trigger, EWorldBuilderTriggerPart Part);
	void RunAction(int32 Trigger, EWorldBuilderTriggerPart Part, int32 Action);
	/**
	 * @brief Decides which line comes after a mark of WorldBuilderBlocks.
	 * @return Whether the run goes on now; otherwise it comes back to a mark in the next look.
	 */
	bool PassMark(const TArray<FWorldBuilderStatement>& Actions, int32 Mark, FPartState& State);
	/** @return PassMark, for a wait for conditions. */
	bool PassWait(const TArray<FWorldBuilderStatement>& Actions, int32 Mark, FPartState& State);
	/** Begins the next round of a loop, or goes on below it. @return PassMark. */
	bool PassLoop(const TArray<FWorldBuilderStatement>& Actions, int32 Mark, FPartState& State);
	void BeginLoop(const FWorldBuilderStatement& Loop, int32 Line, FOrigin& Origin);
	/** @return Whether the innermost loop has the round that it has just begun. */
	bool GetHasRound(const TArray<FWorldBuilderStatement>& Actions, FOrigin& Origin);
	/** Goes to the end of this round, or of the whole loop. @param Line Of LeaveLoop or NextRound. */
	void Jump(const TArray<FWorldBuilderStatement>& Actions, int32 Line, FPartState& State);
	void EndLoop(FOrigin& Origin);
	/** @return Whether the conditions of a block are true at the moment. */
	bool GetDoesBlockHold(const TArray<FWorldBuilderStatement>& Actions, int32 Opener, const FOrigin& Origin);
	/** @return The statement with every calculated number worked out. @param Luck Of its random numbers. */
	FWorldBuilderStatement Calculate(const FWorldBuilderStatement& Statement, const FOrigin& Origin, FRandomStream& Luck) const;
	/** The same for an event: its random numbers stay as they are until it has happened. */
	FWorldBuilderStatement CalculateEvent(int32 Trigger, int32 Event) const;
	double GetNumber(const FWorldBuilderStatement& Source, const FOrigin& Origin, FRandomStream& Luck) const;
	/** @return Whether the variable of the event has its value at the moment. */
	bool GetIsReached(int32 Trigger, int32 Event) const;
	void AdvanceTimers(double PassedSeconds);
	static void AdvanceTimer(FTimerState& Timer, double PassedSeconds);
	/** Pauses a timer or lets it go on. @param Late How long ago that was due; so much more or less has passed. */
	static void PauseTimer(FTimerState& Timer, bool bPauses, double Late);
	/** The timer is at zero: it stops, or begins again. @param Times How often one that repeats has been there since the last look. */
	static void EndTimer(FTimerState& Timer, int32 Times);
	/** @param Late How long ago the action was due. @return Whether the action is about a timer, and done now. */
	bool TryRunTimer(const FWorldBuilderStatement& Statement, double Late);
	/** @return Whole seconds that a timer has left, or that have passed; 0 for one that is stopped. */
	int32 GetSecondsOf(int32 Id, EWorldBuilderTimerPart Part) const;
	EWorldBuilderTimerState GetTimerState(int32 Id) const;
	/** Forgets what a run was about, once it is through. */
	void DropCause(int32& Cause);
	void DropOrigin(FOrigin& Origin);
	/** Writes what can happen many times in each look to the log of the game, as long as there is room for it. */
	void Tell(TFunctionRef<FString()> MakeText);
	/**
	 * @param Key Of a field; WorldBuilderFields::Cause and the others stand for something that only the match knows.
	 * @return What the match knows it by, or INDEX_NONE when there is nothing.
	 */
	int32 FindValue(EWorldBuilderField Field, int32 Key, const FOrigin& Origin) const;
	/**
	 * @brief Puts in every field what the match knows it by.
	 * @return The fields with what the action takes instead, for each value that nobody knows; EWorldBuilderField::Count for a
	 * field that has no such thing.
	 */
	TSet<EWorldBuilderField> NameValues(FWorldBuilderStatement& Statement, const FOrigin& Origin) const;
	/** Takes what the player wants instead of an unknown value. @return Whether there is something. */
	bool TryTakeElse(FWorldBuilderStatement& Statement, EWorldBuilderField Else, const FOrigin& Origin) const;
	/** @return Whether everything that an action needs is there now, also the words in its text. */
	bool TryPrepare(FWorldBuilderStatement& Statement, const FPartState& State, TArray<FString>& OutWords) const;
	/** @return What stands for a mark in a text, or nothing when nobody knows. */
	TOptional<FString> FindWord(int32 MarkId, const FOrigin& Origin) const;
	/** Lets a variable hold a point or units: something of the map, a number of the match or INDEX_NONE. */
	void HoldKey(int32 Id, int32 Key);
	/** Remembers a text, point or unit. @param Statement What TryPrepare has made. */
	void Remember(int32 Trigger, int32 Action, const FWorldBuilderStatement& Statement, const TArray<FString>& Words);
	void Forget(int32 Id);
	bool GetIsFilled(int32 Id) const;
	/** Gives a variable a new value, and looks which events that makes true. */
	void SetVariable(int32 Id, int64 Value);
	/** Hands an action to the match, and remembers the units that it brings. */
	void Execute(int32 Trigger, EWorldBuilderTriggerPart Part, int32 Action);
	/** Remembers what an action has brought for the lines below it. @param Units INDEX_NONE for nobody. */
	void HoldBrought(FPartState& State, const FWorldBuilderStatement& Statement, int32 Units);
	void TurnOn(int32 Trigger);
	/** Lets the events of a trigger begin to look; what is the case already counts as new. */
	void ResetEvents(int32 Trigger);
	int32 FindTrigger(int32 Id) const;
	/** Remembers which events of a trigger wait for a variable. */
	void NoteWatchedVariables(int32 Trigger);
	/** @param Look Asks the match. @return Its answer, or the one from before when nothing has changed since. */
	int32 Ask(const FQuestion& Question, TFunctionRef<int32()> Look) const;
	int32 CountUnitsIn(const FWorldBuilderStatement& Statement) const;
	/** @return Units of a side; for SideHasKind and NumberOfUnitType only those of one type. */
	int32 CountUnitsOf(const FWorldBuilderStatement& Statement) const;
	bool GetHoldsCrane(const FWorldBuilderStatement& Statement) const;
	bool GetHasSquadInBuilding(const FWorldBuilderStatement& Statement) const;
	/** IWorldBuilderTriggerWorld::Execute; every action goes this way. */
	int32 ExecuteInWorld(int32 Trigger, int32 Action, const FWorldBuilderStatement& Statement);

	TArray<FWorldBuilderTrigger> M_Triggers;
	TArray<FTriggerState> M_States;
	// By FWorldBuilderVariable::Id: the number, 1 for yes, or the key of a point or units.
	TMap<int32, int32> M_Variables;
	TMap<int32, FString> M_Texts;
	TMap<int32, EWorldBuilderVariableType> M_Types;
	TMap<int32, FTimerState> M_Timers;
	// In the order in which they came to the screen.
	TArray<FTimerClock> M_Clocks;
	// The place of each trigger by its id.
	TMap<int32, int32> M_Places;
	// By the id of the variable.
	TMap<int32, TArray<FWatched>> M_Watched;
	// Of this look, since the last action.
	mutable TMap<FQuestion, int32> M_Answers;
	IWorldBuilderTriggerWorld& M_World;
	FRandomStream M_Random;
	int32 M_Seed = 0;
	// Triggers that others run, first come first served.
	TArray<int32> M_Calls;
	// How many triggers are running each other at the moment.
	int32 M_CallDepth = 0;
	// Null in a normal match.
	TSharedPtr<FWorldBuilderTriggerLog> M_Log;
	// Of the conditions that were asked last: the first one that was false.
	int32 M_FirstFalse = INDEX_NONE;
	double M_Seconds = 0.0;
	// How long the last look is ago.
	double M_LookSeconds = 0.0;
	FWorldBuilderLogLimit M_LogLimit;
	int32 M_RunsInThisLook = 0;
	int32 M_RoundsInThisLook = 0;
	// While one trigger runs another: the moment that the first has come to, which can be a bit before this look.
	TOptional<double> M_CallerSeconds;
	bool bM_HasStarted = false;
	// Whether the first look has begun: from then on a trigger can be turned on.
	bool bM_HasBegun = false;
	bool bM_HasReportedLoop = false;
	bool bM_HasReportedOwed = false;
	bool bM_HasReportedLimit = false;
};
