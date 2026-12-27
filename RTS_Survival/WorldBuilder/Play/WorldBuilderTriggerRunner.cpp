// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerRunner.h"

#include "Algo/Count.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "WorldBuilderTriggerLog.h"

namespace WorldBuilderTriggerRunnerPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EPart = EWorldBuilderTriggerPart;

	constexpr EPart Parts[] = {EPart::Main, EPart::Complete, EPart::Fail};
	constexpr double SecondsPerMinute = 60.0;
	// Twice what a map can hold: only triggers that run each other in circles come near it.
	constexpr int32 MaxRunsPerLook = WorldBuilderTriggerLimits::MaxTriggers * 2;

	// So many runs of a trigger can wait for the one before.
	constexpr int32 MaxOwed = 100;

	// Looks do not come exactly every half second. A pause as long as the wait of a loop must not swallow each round that comes
	// a hair sooner after its time than the one before.
	constexpr double PauseSlackSeconds = 0.25;
	// Triggers that run each other inside one another; more wait for the end of the look.
	constexpr int32 MaxCallDepth = 24;

	/** @return Whether the event is about any unit or what a player does; the match itself tells each time that it happens. */
	bool GetIsEachTime(const EKind Event)
	{
		return Event == EKind::AnyLost || Event == EKind::AnyAttacked || Event == EKind::AnyEnters || Event == EKind::AnyLeaves
			|| Event == EKind::BuildingBuilt || Event == EKind::UnitTrained || Event == EKind::TechResearched || Event == EKind::Scavenged
			|| Event == EKind::StrikeCalled;
	}

	/** @return Whether what the event is about can be gone once it happens. */
	bool GetIsAboutLost(const EKind Event)
	{
		return Event == EKind::UnitsLeave || Event == EKind::TargetDestroyed || Event == EKind::TargetWeakened;
	}

	/** @return Whether the action is about units that can also be those that the trigger has just created. */
	bool GetIsOrder(const EKind Action)
	{
		return Action == EKind::SetUnitVariable || WorldBuilderStatements::Get(Action).FindField(EWorldBuilderField::Attackers) != nullptr;
	}

	/** @return Whether the runner itself does the action, and it has a number. */
	bool GetIsOfRunner(const EKind Action)
	{
		return Action == EKind::SetVariable || Action == EKind::ChangeVariable || Action == EKind::StartTimer || Action == EKind::AddTimerTime;
	}

	/** @return Whether the match itself lets such an action wait for each of its units, so that the actions below it need not. */
	bool GetWaitsByItself(const EKind Action)
	{
		return GetIsOrder(Action) || Action == EKind::PromoteTarget || Action == EKind::StopTarget || Action == EKind::MarkTarget
			|| Action == EKind::UnmarkTarget;
	}

	/** Calls the visitor for each action whose units have to be ready before a line can run. */
	void ForEachNeeded(const FWorldBuilderStatement& Line, const TFunctionRef<void(int32 Made)> Visitor)
	{
		WorldBuilderEventValues::ForEachIn(Line, [&Line, &Visitor](const int32 Key, const bool bIsPlace)
		{
			const int32 Made = WorldBuilderFields::GetMadeOf(Key);
			if (Made != INDEX_NONE && (bIsPlace || not GetWaitsByItself(Line.Kind)))
			{
				Visitor(Made);
			}
		});
		// An order waits for those who get it, but not for what they attack.
		for (const int32 Key : {Line.ElsePlaceKey, Line.ElseTargetKey, Line.FoeKey})
		{
			if (WorldBuilderFields::GetMadeOf(Key) != INDEX_NONE)
			{
				Visitor(WorldBuilderFields::GetMadeOf(Key));
			}
		}
	}

	/** @return Whether the event can only happen once in a match, so that a trigger that misses it never sees it again. */
	bool GetHappensOnce(const EKind Event)
	{
		return Event == EKind::TargetDestroyed || Event == EKind::ObjectiveCompleted || Event == EKind::ObjectiveFailed;
	}

	/** @return Whether the action makes a new number of the old one: "Add 1" or "Set Count to Count + 1". */
	bool GetCountsOn(const FWorldBuilderStatement& Action)
	{
		return Action.Kind == EKind::ChangeVariable || (Action.Kind == EKind::SetVariable
			&& Action.Numbers.ContainsByPredicate([&Action](const FWorldBuilderNumberStep& Step)
			{
				return Step.Source.Kind == EKind::NumberInVariable && Step.Source.VariableId == Action.VariableId;
			}));
	}

	/** Only triggers with variables, so that maps from before them play as they did. */
	bool GetCounts(const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.GetCanRunAgain() && Trigger.Actions.ContainsByPredicate([](const FWorldBuilderStatement& Action)
		{
			return Action.bIsEnabled && GetCountsOn(Action);
		});
	}

	/** @return Whether the event comes by the clock, so that it has its own pause. */
	bool GetIsByClock(const EKind Event)
	{
		return Event == EKind::EveryMinutes || Event == EKind::TimerEnds;
	}

	/** @return Whether the event can happen several times between two looks, and FEventState::LastCount says how often. */
	bool GetIsCounted(const EKind Event)
	{
		// Two triggers can send one force at the same moment, and two squads can finish a wreck or a capture.
		return Event == EKind::TriggerRan || Event == EKind::TimerEnds || Event == EKind::ForceArrived
			|| Event == EKind::VehicleDugOut || Event == EKind::CaptureTaken;
	}

	/** @return Whether units did it: a trigger that counts them may not miss one while it is busy, as it may miss its own clock. */
	bool GetIsCountedWhileBusy(const EKind Event)
	{
		return Event == EKind::ForceArrived || Event == EKind::VehicleDugOut || Event == EKind::CaptureTaken;
	}

	bool GetAsksForCause(const FWorldBuilderTrigger& Trigger)
	{
		bool bAsks = false;
		FWorldBuilderTrigger Copy = Trigger;
		Copy.ForEachStatement([&bAsks](FWorldBuilderStatement& Statement)
		{
			for (const int32 Key : {WorldBuilderFields::Cause, WorldBuilderFields::Attacker})
			{
				constexpr bool bIsPlace = true;
				bAsks |= WorldBuilderEventValues::GetUses(Statement, Key, bIsPlace) || WorldBuilderEventValues::GetUses(Statement, Key, not bIsPlace);
			}
		});
		return bAsks;
	}

	/** @return Whether an event about a variable is the case with this value. */
	bool GetIsReached(const FWorldBuilderStatement& Event, const int32 Value)
	{
		if (Event.Kind == EKind::SwitchVariableChanges)
		{
			return (Value != 0) == (Event.Switch == EWorldBuilderSwitch::On);
		}
		return WorldBuilderStatements::GetIsRight(Value, Event.Compare, Event.Value);
	}

	bool GetIsAboutVariable(const EKind Event)
	{
		return Event == EKind::VariableReaches || Event == EKind::SwitchVariableChanges;
	}

	/** @return Whether an event of this kind counts by itself, also when others happen at the same moment. */
	bool GetIsNews(const EKind Event)
	{
		return GetIsCounted(Event) || GetIsAboutVariable(Event);
	}

	/** @return Whether the variable is one with the key of a point or units. */
	bool GetHoldsKey(const EWorldBuilderVariableType Type)
	{
		return Type == EWorldBuilderVariableType::Point || Type == EWorldBuilderVariableType::Unit;
	}
}

FWorldBuilderTriggerRunner::FWorldBuilderTriggerRunner(const TArray<FWorldBuilderTrigger>& Triggers,
                                                       IWorldBuilderTriggerWorld& World, const int32 Seed,
                                                       const TArray<FWorldBuilderVariable>& Variables)
	: M_Triggers(Triggers)
	, M_World(World)
	, M_Random(Seed)
	, M_Seed(Seed)
{
	for (const FWorldBuilderVariable& Variable : Variables)
	{
		const bool bHoldsKey = WorldBuilderTriggerRunnerPrivate::GetHoldsKey(Variable.Type);
		M_Variables.Add(Variable.Id, bHoldsKey ? Variable.StartKey : Variable.Start);
		M_Texts.Add(Variable.Id, Variable.StartText);
		M_Types.Add(Variable.Id, Variable.Type);
		if (Variable.Type == EWorldBuilderVariableType::Timer)
		{
			M_Timers.Add(Variable.Id);
		}
	}
	for (int32 Index = 0; Index < M_Triggers.Num(); ++Index)
	{
		M_Places.FindOrAdd(M_Triggers[Index].Id, Index);
		NoteWatchedVariables(Index);
	}
	M_States.SetNum(M_Triggers.Num());
	for (int32 Index = 0; Index < M_Triggers.Num(); ++Index)
	{
		M_States[Index].bIsOn = M_Triggers[Index].bIsInitiallyOn;
		M_States[Index].bAsksForCause = WorldBuilderTriggerRunnerPrivate::GetAsksForCause(M_Triggers[Index]);
		M_States[Index].bCounts = WorldBuilderTriggerRunnerPrivate::GetCounts(M_Triggers[Index]);
		ResetEvents(Index);
	}
}

void FWorldBuilderTriggerRunner::Advance(const float PassedSeconds)
{
	bM_HasBegun = true;
	M_LookSeconds = FMath::Max(PassedSeconds, 0.f);
	M_Seconds += M_LookSeconds;
	M_RunsInThisLook = 0;
	M_RoundsInThisLook = 0;
	M_Answers.Reset();
	AdvanceTimers(FMath::Max(PassedSeconds, 0.f));
	ContinueWaiting();
	RunChosen();
	for (int32 Index = 0; Index < M_Triggers.Num(); ++Index)
	{
		if (M_Triggers[Index].bIsForObjective)
		{
			AdvanceObjective(Index);
			continue;
		}
		if (LookAtEvents(Index))
		{
			RunForEvents(Index);
		}
		RunOwed(Index);
	}
	RunCalls();
	bM_HasStarted = true;
}

void FWorldBuilderTriggerRunner::RunForEvents(const int32 Trigger)
{
	FTriggerState& State = M_States[Trigger];
	if (State.bCounts && GetIsWaiting(Trigger) && WorldBuilderTriggerRunnerPrivate::GetIsCountedWhileBusy(State.Origin.Kind))
	{
		OweOrigin(State);
		return;
	}
	const int32 RunsBefore = State.Runs;
	TryRun(Trigger, ERunReason::Event);
	// A run has taken it over by now.
	DropOrigin(State.Origin);
	const bool bHasRun = State.Runs > RunsBefore;
	for (int32 Index = 0; Index < State.Events.Num(); ++Index)
	{
		const FWorldBuilderStatement& Event = M_Triggers[Trigger].Events[Index];
		for (int32 Time = 0; bHasRun && Time < State.Events[Index].More; ++Time)
		{
			State.Owed.Add(NoteOrigin(State, Index, Event));
		}
		State.Events[Index].More = 0;
	}
}

void FWorldBuilderTriggerRunner::Tell(const TFunctionRef<FString()> MakeText)
{
	if (M_LogLimit.TryTake(M_Seconds))
	{
		M_World.Report(MakeText());
		return;
	}
	if (not bM_HasReportedLimit)
	{
		bM_HasReportedLimit = true;
		M_World.Report(TEXT("the triggers do too much for the log; from here on it leaves lines out"));
	}
}

int32 FWorldBuilderTriggerRunner::CountHappened() const
{
	return Algo::CountIf(M_States, [](const FTriggerState& State) { return State.Runs > 0; });
}

int32 FWorldBuilderTriggerRunner::Ask(const FQuestion& Question, const TFunctionRef<int32()> Look) const
{
	if (const int32* const Known = M_Answers.Find(Question))
	{
		return *Known;
	}
	// An answer never asks another question, so the map stays as it is meanwhile.
	return M_Answers.Add(Question, Look());
}

int32 FWorldBuilderTriggerRunner::CountUnitsIn(const FWorldBuilderStatement& Statement) const
{
	return Ask({Statement.Kind, Statement.PointKey, Statement.Side}, [&]
	{
		return M_World.CountUnitsIn(Statement.PointKey, Statement.Side);
	});
}

int32 FWorldBuilderTriggerRunner::CountUnitsOf(const FWorldBuilderStatement& Statement) const
{
	using EKind = EWorldBuilderStatementKind;
	const bool bIsOneType = Statement.Kind == EKind::SideHasKind || Statement.Kind == EKind::NumberOfUnitType;
	return Ask({Statement.Kind, INDEX_NONE, Statement.Side, Statement.UnitId}, [&]
	{
		return bIsOneType ? M_World.CountUnitsOfKind(Statement.Side, Statement.UnitId) : M_World.CountUnitsOf(Statement.Side);
	});
}

bool FWorldBuilderTriggerRunner::GetHoldsCrane(const FWorldBuilderStatement& Statement) const
{
	return Ask({Statement.Kind, Statement.PointKey, Statement.Side}, [&]
	{
		return M_World.GetHoldsCrane(Statement.PointKey, Statement.Side) ? 1 : 0;
	}) > 0;
}

bool FWorldBuilderTriggerRunner::GetHasSquadInBuilding(const FWorldBuilderStatement& Statement) const
{
	return Ask({Statement.Kind, Statement.PointKey, Statement.Side}, [&]
	{
		return M_World.GetHasSquadInBuilding(Statement.PointKey, Statement.Side) ? 1 : 0;
	}) > 0;
}

int32 FWorldBuilderTriggerRunner::ExecuteInWorld(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement)
{
	// What the action changes counts for the triggers that come later in the same look.
	M_Answers.Reset();
	const int32 Units = M_World.Execute(Trigger, Action, Statement);
	M_World.SetWords({});
	return Units;
}

void FWorldBuilderTriggerRunner::ContinueWaiting()
{
	for (int32 Index = 0; Index < M_States.Num(); ++Index)
	{
		for (const EWorldBuilderTriggerPart Part : WorldBuilderTriggerRunnerPrivate::Parts)
		{
			if (GetIsWaiting(Index, Part) && M_Seconds >= GetPart(Index, Part).WakeSeconds)
			{
				RunActions(Index, Part);
			}
		}
	}
}

bool FWorldBuilderTriggerRunner::GetIsWaiting(const int32 Trigger, const EWorldBuilderTriggerPart Part) const
{
	return M_States.IsValidIndex(Trigger) && M_States[Trigger].Parts[static_cast<int32>(Part)].NextAction != INDEX_NONE;
}

// ---------------------------------------------------------------------------------------------------------- Events

void FWorldBuilderTriggerRunner::ResetEvents(const int32 Trigger)
{
	const TArray<FWorldBuilderStatement>& Events = M_Triggers[Trigger].Events;
	TArray<FEventState>& States = M_States[Trigger].Events;
	for (FEventState& Old : States)
	{
		DropCause(Old.Cause);
	}
	States.Reset();
	for (FOrigin& Owed : M_States[Trigger].Owed)
	{
		DropOrigin(Owed);
	}
	M_States[Trigger].Owed.Reset();
	for (int32 Index = 0; Index < Events.Num(); ++Index)
	{
		const FWorldBuilderStatement& Event = Events[Index];
		FEventState& State = States.AddDefaulted_GetRef();
		State.bIsCalculated = not Event.Numbers.IsEmpty();
		State.SinceSeconds = M_Seconds;
		// A trigger that is turned on later has missed the start, and what other triggers did before.
		State.bWasTrue = Event.Kind == EWorldBuilderStatementKind::MatchStarts && bM_HasStarted;
		const FTimerState* const Timer = Event.Kind == EWorldBuilderStatementKind::TimerEnds ? M_Timers.Find(Event.VariableId) : nullptr;
		State.LastCount = Timer ? Timer->Ends
			: Event.Kind == EWorldBuilderStatementKind::TriggerRan ? GetRuns(FindTrigger(Event.TriggerId)) : 0;
		// The value at the start of the match is no change.
		State.bIsReached = WorldBuilderTriggerRunnerPrivate::GetIsAboutVariable(Event.Kind) && bM_HasBegun
			&& GetIsReached(Trigger, Index);
	}
}

bool FWorldBuilderTriggerRunner::GetIsReached(const int32 Trigger, const int32 Event) const
{
	const FWorldBuilderStatement& Statement = M_Triggers[Trigger].Events[Event];
	const int32 Value = GetVariable(Statement.VariableId);
	return WorldBuilderTriggerRunnerPrivate::GetIsReached(Statement.Numbers.IsEmpty() ? Statement : CalculateEvent(Trigger, Event), Value);
}

bool FWorldBuilderTriggerRunner::LookAtEvents(const int32 Trigger)
{
	const FWorldBuilderTrigger& Each = M_Triggers[Trigger];
	FTriggerState& State = M_States[Trigger];
	if (not Each.bIsEnabled || not State.bIsOn || Each.GetIsThrough(State.Runs))
	{
		return false;
	}
	bool bHappens = false;
	for (int32 Index = 0; Index < Each.Events.Num(); ++Index)
	{
		const FWorldBuilderStatement& Event = Each.Events[Index];
		if (not Event.bIsEnabled || not WorldBuilderStatements::GetIsComplete(Event))
		{
			continue;
		}
		bHappens |= State.Events[Index].bIsCalculated ? LookAtEvent(State, Index, CalculateEvent(Trigger, Index))
			: LookAtEvent(State, Index, Event);
	}
	return bHappens;
}

bool FWorldBuilderTriggerRunner::LookAtEvent(FTriggerState& State, const int32 Event, const FWorldBuilderStatement& Statement)
{
	if (WorldBuilderTriggerRunnerPrivate::GetIsEachTime(Statement.Kind))
	{
		OweEach(State, Event, Statement);
		return false;
	}
	FEventState& Seen = State.Events[Event];
	const bool bIsAboutLost = WorldBuilderTriggerRunnerPrivate::GetIsAboutLost(Statement.Kind);
	if (State.bAsksForCause && bIsAboutLost)
	{
		Seen.Cause = M_World.NoteCause(Statement, Seen.Cause);
	}
	const int32 CountBefore = Seen.LastCount;
	if (not GetHappens(Statement, Seen))
	{
		return false;
	}
	++Seen.Draws;
	Seen.More = WorldBuilderTriggerRunnerPrivate::GetIsCounted(Statement.Kind) ? Seen.LastCount - CountBefore - 1 : 0;
	if (State.bCounts && WorldBuilderTriggerRunnerPrivate::GetHappensOnce(Statement.Kind))
	{
		State.Owed.Add({Seen.Cause, Event, Statement.Kind, {Statement.EventId}});
		Seen.Cause = INDEX_NONE;
		return false;
	}
	FOrigin& Origin = State.Origin;
	const bool bIsSecond = State.bCounts && Origin.Event != INDEX_NONE;
	const bool bIsNews = WorldBuilderTriggerRunnerPrivate::GetIsNews(Statement.Kind);
	if (bIsSecond && not bIsNews && WorldBuilderTriggerRunnerPrivate::GetIsNews(Origin.Kind))
	{
		// The order of the events in the list makes no difference to the count.
		OweOrigin(State);
	}
	if (bIsSecond && bIsNews)
	{
		// Another event of the same moment has its run already. In one run together they would count as one.
		for (int32 Time = 0; Time <= Seen.More; ++Time)
		{
			State.Owed.Add(NoteOrigin(State, Event, Statement));
		}
		Seen.More = 0;
		return false;
	}
	Origin.Ids.Add(Statement.EventId);
	Origin.bIsByClock |= WorldBuilderTriggerRunnerPrivate::GetIsByClock(Statement.Kind);
	const bool bIsFirst = Origin.Event == INDEX_NONE;
	const bool bLooksForCause = State.bAsksForCause && Origin.Cause == INDEX_NONE;
	if (bLooksForCause)
	{
		Origin.Cause = bIsAboutLost ? Seen.Cause : M_World.NoteCause(Statement, INDEX_NONE);
		Seen.Cause = INDEX_NONE;
	}
	// When several events happen at once, the first one that is about something counts.
	if (bIsFirst || (bLooksForCause && Origin.Cause != INDEX_NONE))
	{
		Origin.Event = Event;
		Origin.Kind = Statement.Kind;
	}
	return true;
}

FWorldBuilderTriggerRunner::FOrigin FWorldBuilderTriggerRunner::NoteOrigin(const FTriggerState& State, const int32 Event,
                                                                          const FWorldBuilderStatement& Statement)
{
	return {State.bAsksForCause ? M_World.NoteCause(Statement, INDEX_NONE) : INDEX_NONE, Event, Statement.Kind, {Statement.EventId}};
}

void FWorldBuilderTriggerRunner::OweOrigin(FTriggerState& State)
{
	int32& More = State.Events[State.Origin.Event].More;
	// The run at this same moment is another one, not the same by the clock.
	State.Origin.bIsByClock = false;
	for (int32 Time = 0; Time <= More; ++Time)
	{
		State.Owed.Add(State.Origin);
	}
	More = 0;
	State.Origin = FOrigin();
}

void FWorldBuilderTriggerRunner::OweEach(FTriggerState& State, const int32 Event, const FWorldBuilderStatement& Statement)
{
	for (int32 Cause : M_World.ListHappened(Statement, State.bAsksForCause))
	{
		++State.Events[Event].Draws;
		State.Owed.Add({Cause, Event, Statement.Kind, {Statement.EventId}});
	}
}

bool FWorldBuilderTriggerRunner::GetHappens(const FWorldBuilderStatement& Event, FEventState& State) const
{
	using namespace WorldBuilderTriggerRunnerPrivate;
	const int32 LastCount = State.LastCount;
	switch (Event.Kind)
	{
	case EKind::EveryMinutes:
	{
		const double Interval = FMath::Max(Event.Minutes * SecondsPerMinute, 1.0);
		// A calculated interval can change while it runs, so the end is worked out at each look.
		const double End = State.SinceSeconds + Interval;
		if (M_Seconds < End)
		{
			return false;
		}
		// Counts on from when it should have been, so that it does not run late more and more.
		State.SinceSeconds = End + Interval > M_Seconds ? End : M_Seconds;
		return true;
	}
	case EKind::UnitsLeave:
	case EKind::SideLostAll:
		State.LastCount = Event.Kind == EKind::UnitsLeave ? CountUnitsIn(Event) : CountUnitsOf(Event);
		return LastCount > 0 && State.LastCount == 0;
	case EKind::ForceArrived:
		State.LastCount = M_World.CountArrivals(Event.TargetKey);
		return State.LastCount > LastCount;
	case EKind::VehicleDugOut:
		State.LastCount = M_World.CountDugOut(Event.PointKey, Event.Side);
		return State.LastCount > LastCount;
	case EKind::CaptureTaken:
		State.LastCount = M_World.CountCaptures(Event.PointKey, Event.Side);
		return State.LastCount > LastCount;
	case EKind::TriggerRan:
		State.LastCount = GetRuns(FindTrigger(Event.TriggerId));
		return State.LastCount > LastCount;
	case EKind::TimerEnds:
		State.LastCount = M_Timers.FindRef(Event.VariableId).Ends;
		return State.LastCount > LastCount;
	case EKind::VariableReaches:
	case EKind::SwitchVariableChanges:
	{
		const bool bIsReached = State.bIsReached;
		State.bIsReached = false;
		if (not State.bIsCalculated)
		{
			return bIsReached;
		}
		// What it is compared with changes too. The value at the start of the match is no change.
		const bool bWasTrue = State.bWasTrue;
		State.bWasTrue = WorldBuilderTriggerRunnerPrivate::GetIsReached(Event, GetVariable(Event.VariableId));
		return bIsReached || (bM_HasStarted && State.bWasTrue && not bWasTrue);
	}
	default:
		break;
	}
	const bool bWasTrue = State.bWasTrue;
	State.bWasTrue = GetIsCase(Event);
	return State.bWasTrue && not bWasTrue;
}

bool FWorldBuilderTriggerRunner::GetIsCase(const FWorldBuilderStatement& Event) const
{
	using namespace WorldBuilderTriggerRunnerPrivate;
	switch (Event.Kind)
	{
	case EKind::MatchStarts:
		return true;
	case EKind::TimePassed:
		return M_Seconds >= Event.Minutes * SecondsPerMinute;
	case EKind::UnitsEnter:
		return CountUnitsIn(Event) > 0;
	case EKind::TargetDestroyed:
		// What stayed away at this difficulty was never destroyed.
		return M_World.CountArrivals(Event.TargetKey) > 0 && M_World.CountLiving(Event.TargetKey) == 0;
	case EKind::BaseAttacked:
		return M_World.GetIsBaseAttacked(Event.Bases);
	case EKind::ObjectiveCompleted:
		return M_World.GetObjectiveLeft(Event.Objective) == FWorldBuilderObjectiveProgress::Done;
	case EKind::ObjectiveFailed:
		return M_World.GetObjectiveLeft(Event.Objective) == FWorldBuilderObjectiveProgress::Lost;
	case EKind::ResourceReached:
		return M_World.GetResource(Event.Resource, Event.Side) >= Event.Amount;
	case EKind::TargetWeakened:
		return GetIsWeakened(Event);
	case EKind::TargetFights:
		return M_World.GetIsFighting(Event.TargetKey);
	case EKind::CraneTaken:
		return GetHoldsCrane(Event);
	case EKind::SquadEntersBuilding:
		return GetHasSquadInBuilding(Event);
	case EKind::ResourcesUsedUp:
		return M_World.GetResourcesLeft(Event.PointKey) <= 0.f;
	case EKind::ResourcesRunLow:
		return M_World.GetResourcesLeft(Event.PointKey) < static_cast<float>(Event.Percent);
	case EKind::EnergyRunsShort:
		return M_World.GetIsShortOfEnergy(Event.Side);
	default:
		return false;
	}
}

bool FWorldBuilderTriggerRunner::GetIsWeakened(const FWorldBuilderStatement& Statement) const
{
	return M_World.CountArrivals(Statement.TargetKey) > 0
		&& M_World.GetPercentLeft(Statement.TargetKey) < static_cast<float>(Statement.Percent);
}

// ------------------------------------------------------------------------------------------------------ Conditions

bool FWorldBuilderTriggerRunner::GetDoConditionsHold(const int32 Trigger, const EWorldBuilderTriggerPart Part)
{
	const FWorldBuilderTrigger& Each = M_Triggers[Trigger];
	return GetDoHold(Each.GetStatements(EWorldBuilderStatementRole::Condition, Part), Each.GetNeedsAll(Part), M_States[Trigger].Origin);
}

bool FWorldBuilderTriggerRunner::GetDoHold(const TConstArrayView<FWorldBuilderStatement> Conditions, const bool bNeedsAll,
                                           const FOrigin& Origin)
{
	int32 Asked = 0;
	int32 Held = 0;
	M_FirstFalse = INDEX_NONE;
	for (int32 Index = 0; Index < Conditions.Num(); ++Index)
	{
		if (Conditions[Index].bIsEnabled)
		{
			++Asked;
			const bool bIsTrue = GetIsTrue(Conditions[Index], Origin);
			Held += bIsTrue ? 1 : 0;
			M_FirstFalse = bIsTrue || M_FirstFalse != INDEX_NONE ? M_FirstFalse : Index;
		}
	}
	return Asked == 0 || (bNeedsAll ? Held == Asked : Held > 0);
}

bool FWorldBuilderTriggerRunner::GetIsTrue(const FWorldBuilderStatement& Condition, const FOrigin& Origin)
{
	if (not WorldBuilderStatements::GetIsComplete(Condition))
	{
		return false;
	}
	if (Condition.Kind == EWorldBuilderStatementKind::EventWas)
	{
		return Origin.Ids.Contains(Condition.EventId) != Condition.bIsNegated;
	}
	if (Condition.Kind == EWorldBuilderStatementKind::WaitRanOut)
	{
		return Origin.bWaitRanOut != Condition.bIsNegated;
	}
	FWorldBuilderStatement Named = Condition.Numbers.IsEmpty() ? Condition : Calculate(Condition, Origin, M_Random);
	const bool bIsThere = NameValues(Named, Origin).IsEmpty();
	return (bIsThere && GetIsFact(Named)) != Condition.bIsNegated;
}

bool FWorldBuilderTriggerRunner::GetIsFact(const FWorldBuilderStatement& Condition)
{
	using namespace WorldBuilderTriggerRunnerPrivate;
	using WorldBuilderStatements::GetIsRight;
	constexpr float WholePercent = 100.f;
	switch (Condition.Kind)
	{
	case EKind::ObjectiveIsDone:
		return M_World.GetObjectiveLeft(Condition.Objective) == FWorldBuilderObjectiveProgress::Done;
	case EKind::ObjectiveIsOpen:
		return M_World.GetObjectiveLeft(Condition.Objective) > FWorldBuilderObjectiveProgress::Done;
	case EKind::TargetIsAlive:
		return M_World.CountLiving(Condition.TargetKey) > 0;
	case EKind::TargetIsDestroyed:
		return M_World.CountArrivals(Condition.TargetKey) > 0 && M_World.CountLiving(Condition.TargetKey) == 0;
	case EKind::UnitsInRegion:
		return GetIsRight(CountUnitsIn(Condition), Condition.Compare, Condition.Number);
	case EKind::MatchingUnitsInRegion:
		return GetIsRight(M_World.CountMatching(Condition.PointKey, Condition.Place), Condition.Compare, Condition.Number);
	case EKind::UnitFits:
		return M_World.GetDoesFit(Condition.TargetKey, Condition.Place);
	case EKind::VariableIs:
		return GetIsRight(GetVariable(Condition.VariableId), Condition.Compare, Condition.Value);
	case EKind::SwitchVariableIs:
		return (GetVariable(Condition.VariableId) != 0) == (Condition.Switch == EWorldBuilderSwitch::On);
	case EKind::VariableIsKnown:
		return GetIsFilled(Condition.VariableId);
	case EKind::TimeIsAfter:
		return M_Seconds >= Condition.Minutes * SecondsPerMinute;
	case EKind::TimeIsBefore:
		return M_Seconds < Condition.Minutes * SecondsPerMinute;
	case EKind::DifficultyIsAtLeast:
		return M_World.GetDifficulty() >= Condition.Difficulty;
	case EKind::TriggerHasRun:
		return GetRuns(FindTrigger(Condition.TriggerId)) > 0;
	case EKind::HasResource:
		return M_World.GetResource(Condition.Resource, Condition.Side) >= Condition.Amount;
	case EKind::SideHasUnits:
		return GetIsRight(CountUnitsOf(Condition), Condition.Compare, Condition.Number);
	case EKind::SideHasKind:
		return GetIsRight(CountUnitsOf(Condition), Condition.Compare, Condition.Number);
	case EKind::TargetIsWeakened:
		return GetIsWeakened(Condition);
	case EKind::TargetIsFighting:
		return M_World.GetIsFighting(Condition.TargetKey);
	case EKind::CraneIsHeld:
		return GetHoldsCrane(Condition);
	case EKind::CaptureIsHeld:
		return M_World.GetHoldsCapture(Condition.PointKey, Condition.Side);
	case EKind::SquadIsInBuilding:
		return GetHasSquadInBuilding(Condition);
	case EKind::ResourcesAreUsedUp:
		return M_World.GetResourcesLeft(Condition.PointKey) <= 0.f;
	case EKind::ResourcesAreLow:
		return M_World.GetResourcesLeft(Condition.PointKey) < static_cast<float>(Condition.Percent);
	case EKind::EnergyIsShort:
		return M_World.GetIsShortOfEnergy(Condition.Side);
	case EKind::NumbersCompare:
		return GetIsRight(Condition.Value, Condition.Compare, Condition.SecondValue);
	case EKind::TimerIs:
		return GetTimerState(Condition.VariableId) == Condition.TimerState;
	case EKind::TimerHasLeft:
		return GetIsRight(GetSecondsOf(Condition.VariableId, EWorldBuilderTimerPart::Left), Condition.Compare, FMath::RoundToInt32(Condition.Seconds));
	case EKind::Chance:
		return M_Random.FRandRange(0.f, WholePercent) < static_cast<float>(Condition.Percent);
	default:
		return false;
	}
}

// --------------------------------------------------------------------------------------------------------- Actions

void FWorldBuilderTriggerRunner::RunOwed(const int32 Trigger)
{
	FTriggerState& State = M_States[Trigger];
	int32 Done = 0;
	while (State.Owed.IsValidIndex(Done) && not GetIsWaiting(Trigger)
		&& M_RunsInThisLook < WorldBuilderTriggerRunnerPrivate::MaxRunsPerLook)
	{
		// Nothing may stay behind: a run that turns its own trigger off and on forgets the whole list.
		State.Origin = FOrigin();
		Exchange(State.Origin, State.Owed[Done]);
		++Done;
		// Hits come all the time, so for them the pause counts; for runs of another trigger only when no count would be wrong then.
		const bool bCanPause = State.Origin.Kind == EWorldBuilderStatementKind::AnyAttacked
			|| (State.Origin.Kind == EWorldBuilderStatementKind::TriggerRan && not State.bCounts);
		TryRun(Trigger, bCanPause ? ERunReason::Event : ERunReason::Owed);
		DropOrigin(State.Origin);
	}
	State.Owed.RemoveAt(0, FMath::Min(Done, State.Owed.Num()));
	for (int32 Index = State.Owed.Num() - 1; Index >= 0; --Index)
	{
		if (State.Owed[Index].Kind == EWorldBuilderStatementKind::AnyAttacked)
		{
			DropOrigin(State.Owed[Index]);
			State.Owed.RemoveAt(Index);
		}
	}
	LimitOwed(State);
}

void FWorldBuilderTriggerRunner::LimitOwed(FTriggerState& State)
{
	using namespace WorldBuilderTriggerRunnerPrivate;
	if (State.Owed.Num() <= MaxOwed)
	{
		return;
	}
	for (int32 Index = MaxOwed; Index < State.Owed.Num(); ++Index)
	{
		DropOrigin(State.Owed[Index]);
	}
	State.Owed.SetNum(MaxOwed);
	if (not bM_HasReportedOwed)
	{
		bM_HasReportedOwed = true;
		M_World.Report(TEXT("an event happens more often than its trigger can run; the rest is skipped"));
	}
}

void FWorldBuilderTriggerRunner::TryRun(const int32 Trigger, const ERunReason Reason)
{
	const bool bIsCalled = Reason == ERunReason::Called;
	const bool bIsChosen = Reason == ERunReason::Chosen;
	const FWorldBuilderTrigger& Each = M_Triggers[Trigger];
	FTriggerState& State = M_States[Trigger];
	if (Each.bIsForObjective)
	{
		Tell([Trigger] { return FString::Printf(TEXT("trigger %d decides an objective and cannot be run"), Trigger); });
		return;
	}
	// One that is off only ignores its events.
	const bool bIsOff = not State.bIsOn && not bIsCalled && not bIsChosen;
	if (not Each.bIsEnabled || bIsOff || Each.GetIsThrough(State.Runs))
	{
		return;
	}
	const bool bCanPause = Reason != ERunReason::Owed && not State.Origin.bIsByClock;
	const double PauseSeconds = Each.PauseSeconds - WorldBuilderTriggerRunnerPrivate::PauseSlackSeconds;
	const bool bIsPausing = bCanPause && State.Runs > 0 && M_Seconds - State.StartedSeconds < PauseSeconds;
	// Its clock does not wait for the pause, but another trigger can have run it at this same moment.
	const bool bHasJustRun = State.Origin.bIsByClock && State.Runs > 0 && State.StartedSeconds == M_Seconds && Each.PauseSeconds > 0.f;
	if (GetIsWaiting(Trigger) || bIsPausing || bHasJustRun)
	{
		if (bIsCalled)
		{
			Tell([Trigger] { return FString::Printf(TEXT("trigger %d is called again too soon"), Trigger); });
		}
		return;
	}
	if (not bIsChosen && not GetDoConditionsHold(Trigger))
	{
		Note(EWorldBuilderTriggerLogKind::Held, Trigger, M_FirstFalse);
		return;
	}
	if (++M_RunsInThisLook > WorldBuilderTriggerRunnerPrivate::MaxRunsPerLook)
	{
		M_Calls.Reset();
		if (not bM_HasReportedLoop)
		{
			bM_HasReportedLoop = true;
			M_World.Report(TEXT("the triggers run each other without end; the rest is skipped"));
		}
		return;
	}
	++State.Runs;
	State.StartedSeconds = M_Seconds;
	Tell([this, Trigger] { return FString::Printf(TEXT("trigger %d happens after %.0f s"), Trigger, M_Seconds); });
	Note(EWorldBuilderTriggerLogKind::Ran, Trigger, State.Origin.Event);
	BeginActions(Trigger, EWorldBuilderTriggerPart::Main);
}

void FWorldBuilderTriggerRunner::Call(const int32 Trigger, const double FromSeconds)
{
	if (not M_States.IsValidIndex(Trigger))
	{
		return;
	}
	// One that runs itself, also by way of others, has to be through first.
	if (GetIsWaiting(Trigger) || M_CallDepth >= WorldBuilderTriggerRunnerPrivate::MaxCallDepth)
	{
		M_Calls.Add(Trigger);
		return;
	}
	++M_CallDepth;
	const TGuardValue<TOptional<double>> Caller(M_CallerSeconds, FromSeconds);
	TryRun(Trigger, ERunReason::Called);
	--M_CallDepth;
}

void FWorldBuilderTriggerRunner::RunCalls()
{
	// Running one can add more, and too many of them empty the list.
	for (int32 Index = 0; Index < M_Calls.Num(); ++Index)
	{
		TryRun(M_Calls[Index], ERunReason::Called);
	}
	M_Calls.Reset();
}

void FWorldBuilderTriggerRunner::BeginActions(const int32 Trigger, const EWorldBuilderTriggerPart Part)
{
	FPartState& State = GetPart(Trigger, Part);
	State.NextAction = 0;
	State.JustCreated = INDEX_NONE;
	State.WaitLine = INDEX_NONE;
	State.bWaitsForClock = false;
	State.Origin = M_States[Trigger].Origin;
	M_States[Trigger].Origin = FOrigin();
	M_World.NoteBegin(Trigger, Part);
	RunActions(Trigger, Part);
}

bool FWorldBuilderTriggerRunner::GetNeedsComing(const FWorldBuilderStatement& Line, const FOrigin& Origin) const
{
	bool bNeeds = false;
	WorldBuilderTriggerRunnerPrivate::ForEachNeeded(Line, [this, &Origin, &bNeeds](const int32 Made)
	{
		const int32* const Units = Origin.Made.Find(Made);
		bNeeds |= Units && M_World.GetStateOf(*Units) == EWorldBuilderUnitsState::Coming;
	});
	return bNeeds;
}

bool FWorldBuilderTriggerRunner::GetWaitsForUnits(const TArray<FWorldBuilderStatement>& Actions, const int32 Line,
                                                  const FOrigin& Origin) const
{
	const bool bIsIf = WorldBuilderBlocks::GetHasConditions(Actions[Line].Kind);
	const int32 End = bIsIf ? FMath::Min(WorldBuilderBlocks::Find(Actions, Line).Then, Actions.Num()) : Line + 1;
	bool bWaits = false;
	for (int32 Index = Line; Actions[Line].bIsEnabled && Index < End; ++Index)
	{
		bWaits |= Actions[Index].bIsEnabled && GetNeedsComing(Actions[Index], Origin);
	}
	return bWaits;
}

void FWorldBuilderTriggerRunner::RunActions(const int32 Trigger, const EWorldBuilderTriggerPart Part)
{
	const TArray<FWorldBuilderStatement>& Actions = M_Triggers[Trigger].GetStatements(EWorldBuilderStatementRole::Action, Part);
	FPartState& State = GetPart(Trigger, Part);
	State.Rounds = 0;
	State.FromSeconds = State.bWaitsForClock ? GetEndOfWait(State.WakeSeconds) : M_CallerSeconds.Get(M_Seconds);
	State.bWaitsForClock = false;
	while (Actions.IsValidIndex(State.NextAction))
	{
		// The time limit of "wait until" already counts while the units that it asks about are on their way.
		const FWorldBuilderStatement& Next = Actions[State.NextAction];
		const bool bWaitsForUnits = Next.Kind == EWorldBuilderStatementKind::WaitUntil
			? Next.bIsEnabled && GetNeedsComing(Next, State.Origin) : GetWaitsForUnits(Actions, State.NextAction, State.Origin);
		if (bWaitsForUnits)
		{
			// The match gives up on units that never come, so this ends.
			State.WakeSeconds = M_Seconds;
			return;
		}
		const int32 Index = State.NextAction++;
		const FWorldBuilderStatement& Action = Actions[Index];
		if (WorldBuilderBlocks::GetIsMark(Action.Kind))
		{
			if (not PassMark(Actions, Index, State))
			{
				State.WakeSeconds = M_Seconds;
				return;
			}
			continue;
		}
		const bool bIsAction = WorldBuilderStatements::Get(Action.Kind).Role == EWorldBuilderStatementRole::Action;
		if (not Action.bIsEnabled || not bIsAction || not WorldBuilderStatements::GetIsComplete(Action))
		{
			continue;
		}
		if (Action.Kind == EWorldBuilderStatementKind::Wait)
		{
			State.bWaitsForClock = true;
			State.WakeSeconds = State.FromSeconds + (Action.Numbers.IsEmpty() ? Action : Calculate(Action, State.Origin, M_Random)).Seconds;
			return;
		}
		if (Action.Kind == EWorldBuilderStatementKind::LeaveLoop || Action.Kind == EWorldBuilderStatementKind::NextRound)
		{
			Jump(Actions, Index, State);
			continue;
		}
		RunAction(Trigger, Part, Index);
	}
	State.NextAction = INDEX_NONE;
	DropOrigin(State.Origin);
}

void FWorldBuilderTriggerRunner::DropCause(int32& Cause)
{
	if (Cause != INDEX_NONE)
	{
		M_World.ForgetCause(Cause);
	}
	Cause = INDEX_NONE;
}

void FWorldBuilderTriggerRunner::DropOrigin(FOrigin& Origin)
{
	DropCause(Origin.Cause);
	for (TPair<int32, int32>& Made : Origin.Made)
	{
		DropCause(Made.Value);
	}
	while (not Origin.Loops.IsEmpty())
	{
		EndLoop(Origin);
	}
	Origin = FOrigin();
}

void FWorldBuilderTriggerRunner::SetVariable(const int32 Id, const int64 Value)
{
	int32* const Held = M_Variables.Find(Id);
	if (not Held)
	{
		return;
	}
	const int32 Kept = WorldBuilderVariables::KeepWithinLimits(Value);
	Tell([Id, Kept] { return FString::Printf(TEXT("variable %d is %d"), Id, Kept); });
	if (*Held == Kept)
	{
		// Nothing is reached by it, and each watcher may have to count all units.
		return;
	}
	const TArray<FWatched>* const Watched = M_Watched.Find(Id);
	TArray<bool> WasReached;
	for (int32 Index = 0; Watched && Index < Watched->Num(); ++Index)
	{
		WasReached.Add(GetIsReached((*Watched)[Index].Trigger, (*Watched)[Index].Event));
	}
	*Held = Kept;
	for (int32 Index = 0; Watched && Index < Watched->Num(); ++Index)
	{
		const FWatched& Each = (*Watched)[Index];
		const bool bIsReached = M_States[Each.Trigger].bIsOn && not WasReached[Index] && GetIsReached(Each.Trigger, Each.Event);
		M_States[Each.Trigger].Events[Each.Event].bIsReached |= bIsReached;
	}
}

void FWorldBuilderTriggerRunner::NoteWatchedVariables(const int32 Trigger)
{
	const TArray<FWorldBuilderStatement>& Events = M_Triggers[Trigger].Events;
	for (int32 Index = 0; Index < Events.Num(); ++Index)
	{
		if (not WorldBuilderTriggerRunnerPrivate::GetIsAboutVariable(Events[Index].Kind))
		{
			continue;
		}
		TSet<int32> Ids = {Events[Index].VariableId};
		for (const FWorldBuilderNumberStep& Step : Events[Index].Numbers)
		{
			Ids.Add(Step.Source.VariableId);
		}
		Ids.Remove(INDEX_NONE);
		for (const int32 Id : Ids)
		{
			M_Watched.FindOrAdd(Id).Add({Trigger, Index});
		}
	}
}

void FWorldBuilderTriggerRunner::RunAction(const int32 Trigger, const EWorldBuilderTriggerPart Part, const int32 Action)
{
	const FWorldBuilderStatement& Written = M_Triggers[Trigger].GetStatements(EWorldBuilderStatementRole::Action, Part)[Action];
	const bool bIsCalculated = not Written.Numbers.IsEmpty() && WorldBuilderTriggerRunnerPrivate::GetIsOfRunner(Written.Kind);
	const FWorldBuilderStatement Calculated = bIsCalculated ? Calculate(Written, GetPart(Trigger, Part).Origin, M_Random)
		: FWorldBuilderStatement();
	const FWorldBuilderStatement& Statement = bIsCalculated ? Calculated : Written;
	const int32 Other = FindTrigger(Statement.TriggerId);
	if (TryRunTimer(Statement, M_Seconds - GetPart(Trigger, Part).FromSeconds))
	{
		return;
	}
	switch (Statement.Kind)
	{
	case EWorldBuilderStatementKind::RunTrigger:
		Call(Other, GetPart(Trigger, Part).FromSeconds);
		break;
	case EWorldBuilderStatementKind::TurnTriggerOn:
		TurnOn(Other);
		break;
	case EWorldBuilderStatementKind::TurnTriggerOff:
		if (M_States.IsValidIndex(Other))
		{
			M_States[Other].bIsOn = false;
		}
		break;
	case EWorldBuilderStatementKind::SetVariable:
		SetVariable(Statement.VariableId, Statement.Value);
		break;
	case EWorldBuilderStatementKind::ChangeVariable:
		SetVariable(Statement.VariableId, static_cast<int64>(GetVariable(Statement.VariableId)) + Statement.Value);
		break;
	case EWorldBuilderStatementKind::SetSwitchVariable:
		SetVariable(Statement.VariableId, Statement.Switch == EWorldBuilderSwitch::On ? 1 : 0);
		break;
	case EWorldBuilderStatementKind::ForgetVariable:
		Forget(Statement.VariableId);
		break;
	default:
		Execute(Trigger, Part, Action);
		break;
	}
}

void FWorldBuilderTriggerRunner::Execute(const int32 Trigger, const EWorldBuilderTriggerPart Part, const int32 Action)
{
	using namespace WorldBuilderTriggerRunnerPrivate;
	const FWorldBuilderTrigger& Each = M_Triggers[Trigger];
	FPartState& State = GetPart(Trigger, Part);
	FWorldBuilderStatement Statement = WorldBuilderObjectiveTriggers::Resolve(
		Each, Each.GetStatements(EWorldBuilderStatementRole::Action, Part)[Action]);
	if (not Statement.Numbers.IsEmpty())
	{
		Statement = Calculate(Statement, State.Origin, M_Random);
	}
	const int32 Number = FWorldBuilderTrigger::GetActionNumber(Part, Action);
	if (WorldBuilderNumbers::GetIsForNothing(Statement))
	{
		HoldBrought(State, Statement, INDEX_NONE);
		return;
	}
	TArray<FString> Words;
	if (not TryPrepare(Statement, State, Words))
	{
		HoldBrought(State, Statement, INDEX_NONE);
		Tell([Trigger, Number] { return FString::Printf(TEXT("trigger %d skips action %d: a value is unknown"), Trigger, Number); });
		Note(EWorldBuilderTriggerLogKind::Skipped, Trigger, Number);
		++M_States[Trigger].Skipped;
		return;
	}
	if (Statement.Kind == EKind::SetTextVariable || Statement.Kind == EKind::SetPointVariable || Statement.Kind == EKind::SetUnitVariable)
	{
		Remember(Trigger, Number, Statement, Words);
		return;
	}
	if (Statement.Kind == EKind::ShowTimer)
	{
		M_Clocks.RemoveAll([&Statement](const FTimerClock& Clock) { return Clock.Id == Statement.VariableId; });
		M_Clocks.Add({Statement.VariableId, WorldBuilderStatements::FillText(Statement, Words), Statement.TimerPart});
		return;
	}
	M_World.SetWords(Words);
	HoldBrought(State, Statement, ExecuteInWorld(Trigger, Number, Statement));
}

void FWorldBuilderTriggerRunner::HoldBrought(FPartState& State, const FWorldBuilderStatement& Statement, const int32 Units)
{
	using namespace WorldBuilderTriggerRunnerPrivate;
	if (Statement.Kind == EKind::CreateUnits || Statement.Kind == EKind::SendForce)
	{
		State.JustCreated = Units;
	}
	if (not WorldBuilderStatements::GetBringsUnits(Statement.Kind) || Statement.EventId == INDEX_NONE)
	{
		return;
	}
	// In a loop the units of this round take the place of those of the last one, also when it brings nobody.
	int32 Before = INDEX_NONE;
	State.Origin.Made.RemoveAndCopyValue(Statement.EventId, Before);
	DropCause(Before);
	if (Units != INDEX_NONE)
	{
		State.Origin.Made.Add(Statement.EventId, M_World.HoldMade(Units));
	}
}

// ---------------------------------------------------------------------------------------- What only the match knows

int32 FWorldBuilderTriggerRunner::FindValue(const EWorldBuilderField Field, const int32 Key, const FOrigin& Origin) const
{
	if (WorldBuilderFields::GetIsOfVariable(Field, Key))
	{
		const int32* const Held = M_Variables.Find(WorldBuilderFields::GetVariableOf(Key));
		return Held ? *Held : INDEX_NONE;
	}
	if (WorldBuilderFields::GetIsPicked(Field, Key))
	{
		const int32 Loop = Origin.Loops.FindLastByPredicate([](const FLoop& Each) { return Each.Unit != INDEX_NONE; });
		return Loop == INDEX_NONE ? INDEX_NONE : Origin.Loops[Loop].Unit;
	}
	if (WorldBuilderFields::GetIsMade(Field, Key))
	{
		const int32* const Units = Origin.Made.Find(WorldBuilderFields::GetMadeOf(Key));
		return Units && M_World.GetStateOf(*Units) != EWorldBuilderUnitsState::Nobody ? *Units : INDEX_NONE;
	}
	if (not WorldBuilderFields::GetIsCause(Field, Key))
	{
		return Key;
	}
	// A captured post has a place, but there is no unit that set the trigger off.
	const bool bIsGiven = WorldBuilderEventValues::GetGives(Origin.Kind, Key, WorldBuilderFields::GetIsPlace(Field));
	if (not bIsGiven || Origin.Cause == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	return Key == WorldBuilderFields::Attacker ? M_World.GetAttackerOf(Origin.Cause) : Origin.Cause;
}

TSet<EWorldBuilderField> FWorldBuilderTriggerRunner::NameValues(FWorldBuilderStatement& Statement, const FOrigin& Origin) const
{
	TSet<EWorldBuilderField> Unknown;
	WorldBuilderStatements::ForEachField(Statement, [&](const FWorldBuilderFieldInfo& Info)
	{
		const int32 Key = Statement.GetKey(Info.Field);
		const bool bIsOfMatch = WorldBuilderFields::GetIsValue(Info.Field, Key) || WorldBuilderFields::GetIsOfVariable(Info.Field, Key);
		const int32 Value = bIsOfMatch ? FindValue(Info.Field, Key, Origin) : INDEX_NONE;
		if (bIsOfMatch)
		{
			Statement.SetKey(Info.Field, Value);
		}
		if (bIsOfMatch && Value == INDEX_NONE)
		{
			Unknown.Add(WorldBuilderStatements::GetElseField(Statement.Kind, Info.Field));
		}
	});
	return Unknown;
}

bool FWorldBuilderTriggerRunner::TryTakeElse(FWorldBuilderStatement& Statement, const EWorldBuilderField Else, const FOrigin& Origin) const
{
	const int32 Value = Else == EWorldBuilderField::Count ? INDEX_NONE : FindValue(Else, Statement.GetKey(Else), Origin);
	if (Value == INDEX_NONE)
	{
		return false;
	}
	if (Else == EWorldBuilderField::ElsePlace)
	{
		Statement.Place = FWorldBuilderPlace();
		Statement.PointKey = Value;
		return true;
	}
	Statement.TargetKey = Value;
	return true;
}

bool FWorldBuilderTriggerRunner::TryPrepare(FWorldBuilderStatement& Statement, const FPartState& State, TArray<FString>& OutWords) const
{
	TSet<EWorldBuilderField> Unknown = NameValues(Statement, State.Origin);
	const bool bIsJustCreated = WorldBuilderTriggerRunnerPrivate::GetIsOrder(Statement.Kind)
		&& Statement.TargetKey == WorldBuilderFields::JustCreated;
	if (bIsJustCreated)
	{
		Statement.TargetKey = State.JustCreated;
	}
	if (bIsJustCreated && Statement.TargetKey == INDEX_NONE)
	{
		// Nothing was created.
		const bool bIsRemembered = Statement.Kind == EWorldBuilderStatementKind::SetUnitVariable;
		Unknown.Add(bIsRemembered ? EWorldBuilderField::ElseTarget : EWorldBuilderField::ElseAttackers);
	}
	for (const EWorldBuilderField Else : Unknown)
	{
		if (not TryTakeElse(Statement, Else, State.Origin))
		{
			return false;
		}
	}
	for (const int32 Mark : WorldBuilderVariableTexts::ListIds(Statement.Text))
	{
		const FString Word = FindWord(Mark, State.Origin).Get(Statement.ElseText.TrimStartAndEnd());
		if (Word.IsEmpty())
		{
			return false;
		}
		OutWords.Add(Word);
	}
	return true;
}

TOptional<FString> FWorldBuilderTriggerRunner::FindWord(const int32 MarkId, const FOrigin& Origin) const
{
	const int32 EventKey = WorldBuilderVariableTexts::GetEventKey(MarkId);
	if (EventKey != INDEX_NONE)
	{
		const int32 Unit = FindValue(EWorldBuilderField::Target, EventKey, Origin);
		return Unit == INDEX_NONE ? TOptional<FString>() : M_World.GetNameOf(Unit);
	}
	const int32 Value = GetVariable(MarkId);
	switch (M_Types.FindRef(MarkId))
	{
	case EWorldBuilderVariableType::Number: return FString::FromInt(Value);
	case EWorldBuilderVariableType::YesNo: return WorldBuilderVariables::GetYesNo(Value != 0);
	case EWorldBuilderVariableType::Text: return GetIsFilled(MarkId) ? GetText(MarkId) : TOptional<FString>();
	case EWorldBuilderVariableType::Timer: return WorldBuilderVariables::GetClock(GetSecondsOf(MarkId, EWorldBuilderTimerPart::Left));
	default: return Value == INDEX_NONE ? TOptional<FString>() : M_World.GetNameOf(Value);
	}
}

void FWorldBuilderTriggerRunner::HoldKey(const int32 Id, const int32 Key)
{
	int32* const Held = M_Variables.Find(Id);
	if (not Held)
	{
		return;
	}
	// The numbers of the match are below INDEX_NONE, and no two variables have the same.
	if (*Held < INDEX_NONE)
	{
		M_World.ForgetCause(*Held);
	}
	*Held = Key;
	Tell([Id, Key] { return FString::Printf(TEXT("variable %d holds %d"), Id, Key); });
}

void FWorldBuilderTriggerRunner::Remember(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement,
                                          const TArray<FString>& Words)
{
	if (Statement.Kind == EWorldBuilderStatementKind::SetTextVariable)
	{
		const FString Text = WorldBuilderTextCut::Left(WorldBuilderVariableTexts::Fill(Statement.Text, Words), WorldBuilderVariableLimits::MaxTextLength);
		M_Texts.Add(Statement.VariableId, Text);
		Tell([&Statement, &Text] { return FString::Printf(TEXT("variable %d is \"%s\""), Statement.VariableId, *Text); });
		return;
	}
	const bool bIsPoint = Statement.Kind == EWorldBuilderStatementKind::SetPointVariable;
	const int32 Key = bIsPoint ? Statement.PointKey : Statement.TargetKey;
	const bool bIsUnitOfMap = not bIsPoint && Key > 0;
	const bool bIsPointOfMap = bIsPoint && Statement.Place.Kind == EWorldBuilderPlaceKind::Point && Key > 0 && M_World.GetIsPoint(Key);
	// What is on the map keeps its key; the match has to remember the rest.
	// The world hears of a point too, for "the same place" of the next action.
	const int32 InWorld = bIsUnitOfMap ? INDEX_NONE : ExecuteInWorld(Trigger, Action, Statement);
	if (bIsPointOfMap && InWorld < INDEX_NONE)
	{
		M_World.ForgetCause(InWorld);
	}
	const int32 Held = bIsUnitOfMap || bIsPointOfMap ? Key : InWorld;
	if (Held == INDEX_NONE)
	{
		Note(EWorldBuilderTriggerLogKind::Skipped, Trigger, Action);
		++M_States[Trigger].Skipped;
		return;
	}
	HoldKey(Statement.VariableId, Held);
}

void FWorldBuilderTriggerRunner::Forget(const int32 Id)
{
	if (M_Types.FindRef(Id) == EWorldBuilderVariableType::Text)
	{
		M_Texts.Add(Id, FString());
		return;
	}
	if (WorldBuilderTriggerRunnerPrivate::GetHoldsKey(M_Types.FindRef(Id)))
	{
		HoldKey(Id, INDEX_NONE);
	}
}

bool FWorldBuilderTriggerRunner::GetIsFilled(const int32 Id) const
{
	const bool bHoldsKey = WorldBuilderTriggerRunnerPrivate::GetHoldsKey(M_Types.FindRef(Id));
	return bHoldsKey ? GetVariable(Id) != INDEX_NONE : not GetText(Id).IsEmpty();
}

void FWorldBuilderTriggerRunner::TurnOn(const int32 Trigger)
{
	if (not M_States.IsValidIndex(Trigger) || M_States[Trigger].bIsOn)
	{
		return;
	}
	M_States[Trigger].bIsOn = true;
	ResetEvents(Trigger);
}

int32 FWorldBuilderTriggerRunner::FindTrigger(const int32 Id) const
{
	const int32* const Place = M_Places.Find(Id);
	return Place ? *Place : INDEX_NONE;
}
