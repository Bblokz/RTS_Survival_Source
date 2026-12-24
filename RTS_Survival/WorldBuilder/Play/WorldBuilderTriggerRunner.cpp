// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerRunner.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "WorldBuilderTriggerLog.h"

namespace WorldBuilderTriggerRunnerPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EPart = EWorldBuilderTriggerPart;

	constexpr EPart Parts[] = {EPart::Main, EPart::Complete, EPart::Fail};
	constexpr double SecondsPerMinute = 60.0;
	// Twice what a map can hold: only triggers that run each other in circles come near it.
	constexpr int32 MaxRunsPerLook = WorldBuilderTriggerLimits::MaxTriggers * 2;

	bool GetIsRight(const int32 Seen, const EWorldBuilderCompare Compare, const int32 Wanted)
	{
		switch (Compare)
		{
		case EWorldBuilderCompare::AtMost: return Seen <= Wanted;
		case EWorldBuilderCompare::Exactly: return Seen == Wanted;
		default: return Seen >= Wanted;
		}
	}

	/** @return Whether what the event is about can be gone once it happens. */
	bool GetIsAboutLost(const EKind Event)
	{
		return Event == EKind::UnitsLeave || Event == EKind::TargetDestroyed || Event == EKind::TargetWeakened;
	}

	/** @return Whether the action is an order to units, which can also be those that the trigger has just created. */
	bool GetIsOrder(const EKind Action)
	{
		return Action == EKind::OrderAttack || Action == EKind::OrderRetreat || Action == EKind::OrderDigIn;
	}

	/** @return Whether the event can only happen once in a match, so that a trigger that misses it never sees it again. */
	bool GetHappensOnce(const EKind Event)
	{
		return Event == EKind::TargetDestroyed || Event == EKind::ObjectiveCompleted || Event == EKind::ObjectiveFailed;
	}

	/** Only triggers with variables, so that maps from before them play as they did. */
	bool GetCounts(const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.bRepeats && Trigger.Actions.ContainsByPredicate([](const FWorldBuilderStatement& Action)
		{
			return Action.Kind == EKind::ChangeVariable && Action.bIsEnabled;
		});
	}

	bool GetAsksForCause(const FWorldBuilderTrigger& Trigger)
	{
		bool bAsks = false;
		FWorldBuilderTrigger Copy = Trigger;
		Copy.ForEachStatement([&bAsks](FWorldBuilderStatement& Statement)
		{
			WorldBuilderStatements::ForEachKey(Statement, [&bAsks](const EWorldBuilderField Field, const int32& Key)
			{
				bAsks |= WorldBuilderFields::GetIsCause(Field, Key);
			});
		});
		return bAsks;
	}

	/** @return Whether everything that the statement asks for is there, now that the cause has its number. */
	bool TryNameCause(FWorldBuilderStatement& Statement, const int32 Cause)
	{
		bool bIsThere = true;
		WorldBuilderStatements::ForEachKey(Statement, [&bIsThere, Cause](const EWorldBuilderField Field, int32& Key)
		{
			const bool bAsks = WorldBuilderFields::GetIsCause(Field, Key);
			Key = bAsks ? Cause : Key;
			bIsThere &= not bAsks || Cause != INDEX_NONE;
		});
		return bIsThere;
	}
}

FWorldBuilderTriggerRunner::FWorldBuilderTriggerRunner(const TArray<FWorldBuilderTrigger>& Triggers,
                                                       IWorldBuilderTriggerWorld& World, const int32 Seed,
                                                       const TArray<FWorldBuilderVariable>& Variables)
	: M_Triggers(Triggers)
	, M_World(World)
	, M_Random(Seed)
{
	for (const FWorldBuilderVariable& Variable : Variables)
	{
		M_Variables.Add(Variable.Id, Variable.Start);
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
	M_Seconds += FMath::Max(PassedSeconds, 0.f);
	M_RunsInThisLook = 0;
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
			TryRun(Index, ERunReason::Event);
			// A run has taken it over by now.
			DropCause(M_States[Index].Cause);
		}
		RunOwed(Index);
	}
	RunCalls();
	bM_HasStarted = true;
}

uint32 FWorldBuilderTriggerRunner::GetHappened() const
{
	uint32 Happened = 0;
	for (int32 Index = 0; Index < M_States.Num(); ++Index)
	{
		Happened |= M_States[Index].Runs > 0 ? 1u << Index : 0u;
	}
	return Happened;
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
	for (int32& Owed : M_States[Trigger].Owed)
	{
		DropCause(Owed);
	}
	M_States[Trigger].Owed.Reset();
	for (const FWorldBuilderStatement& Event : Events)
	{
		FEventState& State = States.AddDefaulted_GetRef();
		// A trigger that is turned on later has missed the start, and what other triggers did before.
		State.bWasTrue = Event.Kind == EWorldBuilderStatementKind::MatchStarts && bM_HasStarted;
		State.LastCount = Event.Kind == EWorldBuilderStatementKind::TriggerRan ? GetRuns(FindTrigger(Event.TriggerId)) : 0;
		State.NextSeconds = M_Seconds + Event.Minutes * WorldBuilderTriggerRunnerPrivate::SecondsPerMinute;
		// The value at the start of the match is no change.
		State.bIsReached = Event.Kind == EWorldBuilderStatementKind::VariableReaches && bM_HasStarted
			&& WorldBuilderTriggerRunnerPrivate::GetIsRight(GetVariable(Event.VariableId), Event.Compare, Event.Value);
	}
}

bool FWorldBuilderTriggerRunner::LookAtEvents(const int32 Trigger)
{
	const FWorldBuilderTrigger& Each = M_Triggers[Trigger];
	FTriggerState& State = M_States[Trigger];
	const bool bIsThrough = State.Runs > 0 && not Each.bRepeats;
	if (not Each.bIsEnabled || not State.bIsOn || bIsThrough)
	{
		return false;
	}
	bool bHappens = false;
	for (int32 Index = 0; Index < Each.Events.Num(); ++Index)
	{
		const FWorldBuilderStatement& Event = Each.Events[Index];
		if (Event.bIsEnabled && WorldBuilderStatements::GetIsComplete(Event))
		{
			bHappens |= LookAtEvent(State, Index, Event);
		}
	}
	return bHappens;
}

bool FWorldBuilderTriggerRunner::LookAtEvent(FTriggerState& State, const int32 Event, const FWorldBuilderStatement& Statement)
{
	FEventState& Seen = State.Events[Event];
	const bool bIsAboutLost = WorldBuilderTriggerRunnerPrivate::GetIsAboutLost(Statement.Kind);
	if (State.bAsksForCause && bIsAboutLost)
	{
		Seen.Cause = M_World.NoteCause(Statement, Seen.Cause);
	}
	if (not GetHappens(Statement, Seen))
	{
		return false;
	}
	if (State.bCounts && WorldBuilderTriggerRunnerPrivate::GetHappensOnce(Statement.Kind))
	{
		State.Owed.Add(Seen.Cause);
		Seen.Cause = INDEX_NONE;
		return false;
	}
	// When several events happen at once, the first one that is about something counts.
	if (State.bAsksForCause && State.Cause == INDEX_NONE)
	{
		State.Cause = bIsAboutLost ? Seen.Cause : M_World.NoteCause(Statement, INDEX_NONE);
		Seen.Cause = INDEX_NONE;
	}
	return true;
}

bool FWorldBuilderTriggerRunner::GetHappens(const FWorldBuilderStatement& Event, FEventState& State) const
{
	using namespace WorldBuilderTriggerRunnerPrivate;
	const int32 LastCount = State.LastCount;
	switch (Event.Kind)
	{
	case EKind::EveryMinutes:
		if (M_Seconds < State.NextSeconds)
		{
			return false;
		}
		State.NextSeconds = M_Seconds + FMath::Max(Event.Minutes * SecondsPerMinute, 1.0);
		return true;
	case EKind::UnitsLeave:
	case EKind::SideLostAll:
		State.LastCount = Event.Kind == EKind::UnitsLeave ? M_World.CountUnitsIn(Event.PointKey, Event.Side)
		                                                 : M_World.CountUnitsOf(Event.Side);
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
	case EKind::VariableReaches:
	{
		const bool bIsReached = State.bIsReached;
		State.bIsReached = false;
		return bIsReached;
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
		return M_World.CountUnitsIn(Event.PointKey, Event.Side) > 0;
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
		return M_World.GetHoldsCrane(Event.PointKey, Event.Side);
	case EKind::SquadEntersBuilding:
		return M_World.GetHasSquadInBuilding(Event.PointKey, Event.Side);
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
	return GetDoHold(Each.GetStatements(EWorldBuilderStatementRole::Condition, Part), Each.GetNeedsAll(Part), M_States[Trigger].Cause);
}

bool FWorldBuilderTriggerRunner::GetDoHold(const TConstArrayView<FWorldBuilderStatement> Conditions, const bool bNeedsAll,
                                           const int32 Cause)
{
	int32 Asked = 0;
	int32 Held = 0;
	M_FirstFalse = INDEX_NONE;
	for (int32 Index = 0; Index < Conditions.Num(); ++Index)
	{
		if (Conditions[Index].bIsEnabled)
		{
			++Asked;
			const bool bIsTrue = GetIsTrue(Conditions[Index], Cause);
			Held += bIsTrue ? 1 : 0;
			M_FirstFalse = bIsTrue || M_FirstFalse != INDEX_NONE ? M_FirstFalse : Index;
		}
	}
	return Asked == 0 || (bNeedsAll ? Held == Asked : Held > 0);
}

bool FWorldBuilderTriggerRunner::GetIsTrue(const FWorldBuilderStatement& Condition, const int32 Cause)
{
	if (not WorldBuilderStatements::GetIsComplete(Condition))
	{
		return false;
	}
	FWorldBuilderStatement Named = Condition;
	const bool bIsThere = WorldBuilderTriggerRunnerPrivate::TryNameCause(Named, Cause);
	return (bIsThere && GetIsFact(Named)) != Condition.bIsNegated;
}

bool FWorldBuilderTriggerRunner::GetIsFact(const FWorldBuilderStatement& Condition)
{
	using namespace WorldBuilderTriggerRunnerPrivate;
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
		return GetIsRight(M_World.CountUnitsIn(Condition.PointKey, Condition.Side), Condition.Compare, Condition.Number);
	case EKind::VariableIs:
		return GetIsRight(GetVariable(Condition.VariableId), Condition.Compare, Condition.Value);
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
		return GetIsRight(M_World.CountUnitsOf(Condition.Side), Condition.Compare, Condition.Number);
	case EKind::SideHasKind:
		return GetIsRight(M_World.CountUnitsOfKind(Condition.Side, Condition.UnitId), Condition.Compare, Condition.Number);
	case EKind::TargetIsWeakened:
		return GetIsWeakened(Condition);
	case EKind::TargetIsFighting:
		return M_World.GetIsFighting(Condition.TargetKey);
	case EKind::CraneIsHeld:
		return M_World.GetHoldsCrane(Condition.PointKey, Condition.Side);
	case EKind::CaptureIsHeld:
		return M_World.GetHoldsCapture(Condition.PointKey, Condition.Side);
	case EKind::SquadIsInBuilding:
		return M_World.GetHasSquadInBuilding(Condition.PointKey, Condition.Side);
	case EKind::ResourcesAreUsedUp:
		return M_World.GetResourcesLeft(Condition.PointKey) <= 0.f;
	case EKind::ResourcesAreLow:
		return M_World.GetResourcesLeft(Condition.PointKey) < static_cast<float>(Condition.Percent);
	case EKind::EnergyIsShort:
		return M_World.GetIsShortOfEnergy(Condition.Side);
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
	while (not State.Owed.IsEmpty() && not GetIsWaiting(Trigger))
	{
		State.Cause = State.Owed[0];
		State.Owed.RemoveAt(0);
		TryRun(Trigger, ERunReason::Owed);
		DropCause(State.Cause);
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
		M_World.Report(FString::Printf(TEXT("trigger %d decides an objective and cannot be run"), Trigger));
		return;
	}
	const bool bIsThrough = State.Runs > 0 && not Each.bRepeats;
	// One that is off only ignores its events.
	const bool bIsOff = not State.bIsOn && not bIsCalled && not bIsChosen;
	if (not Each.bIsEnabled || bIsOff || bIsThrough)
	{
		return;
	}
	const bool bIsPausing = Reason != ERunReason::Owed && State.Runs > 0 && M_Seconds - State.StartedSeconds < Each.PauseSeconds;
	if (GetIsWaiting(Trigger) || bIsPausing)
	{
		if (bIsCalled)
		{
			M_World.Report(FString::Printf(TEXT("trigger %d is called again too soon"), Trigger));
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
	M_World.Report(FString::Printf(TEXT("trigger %d happens after %.0f s"), Trigger, M_Seconds));
	Note(EWorldBuilderTriggerLogKind::Ran, Trigger);
	BeginActions(Trigger, EWorldBuilderTriggerPart::Main);
}

void FWorldBuilderTriggerRunner::RunCalls()
{
	while (M_Calls.Num() > 0)
	{
		const int32 Trigger = M_Calls[0];
		M_Calls.RemoveAt(0);
		TryRun(Trigger, ERunReason::Called);
	}
}

void FWorldBuilderTriggerRunner::BeginActions(const int32 Trigger, const EWorldBuilderTriggerPart Part)
{
	FPartState& State = GetPart(Trigger, Part);
	State.NextAction = 0;
	State.JustCreated = INDEX_NONE;
	State.Cause = M_States[Trigger].Cause;
	M_States[Trigger].Cause = INDEX_NONE;
	RunActions(Trigger, Part);
}

void FWorldBuilderTriggerRunner::RunActions(const int32 Trigger, const EWorldBuilderTriggerPart Part)
{
	const TArray<FWorldBuilderStatement>& Actions = M_Triggers[Trigger].GetStatements(EWorldBuilderStatementRole::Action, Part);
	FPartState& State = GetPart(Trigger, Part);
	while (Actions.IsValidIndex(State.NextAction))
	{
		const int32 Index = State.NextAction++;
		const FWorldBuilderStatement& Action = Actions[Index];
		if (Action.Kind == EWorldBuilderStatementKind::IfBlock || Action.Kind == EWorldBuilderStatementKind::ElseBlock)
		{
			State.NextAction = PassMark(Actions, Index, State.Cause);
			continue;
		}
		const bool bIsAction = WorldBuilderStatements::Get(Action.Kind).Role == EWorldBuilderStatementRole::Action
			&& not WorldBuilderBlocks::GetIsMark(Action.Kind);
		if (not Action.bIsEnabled || not bIsAction || not WorldBuilderStatements::GetIsComplete(Action))
		{
			continue;
		}
		if (Action.Kind == EWorldBuilderStatementKind::Wait)
		{
			State.WakeSeconds = M_Seconds + Action.Seconds;
			return;
		}
		RunAction(Trigger, Part, Index);
	}
	State.NextAction = INDEX_NONE;
	DropCause(State.Cause);
}

int32 FWorldBuilderTriggerRunner::PassMark(const TArray<FWorldBuilderStatement>& Actions, const int32 Mark, const int32 Cause)
{
	using namespace WorldBuilderTriggerRunnerPrivate;
	if (Actions[Mark].Kind == EKind::ElseBlock)
	{
		// The file refuses an Else without its If; should one ever get here, the actions only go on.
		return FMath::Max(WorldBuilderBlocks::FindAround(Actions, Mark).End, Mark) + 1;
	}
	const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::Find(Actions, Mark);
	if (not Actions[Mark].bIsEnabled)
	{
		return Block.End + 1;
	}
	const int32 First = Mark + 1;
	const bool bNeedsAll = Actions[Mark].Needs == EWorldBuilderNeeds::AllConditions;
	const TConstArrayView<FWorldBuilderStatement> Conditions = MakeArrayView(Actions).Mid(First, FMath::Max(Block.Then - First, 0));
	return (GetDoHold(Conditions, bNeedsAll, Cause) ? Block.Then : Block.Else) + 1;
}

void FWorldBuilderTriggerRunner::DropCause(int32& Cause)
{
	if (Cause != INDEX_NONE)
	{
		M_World.ForgetCause(Cause);
	}
	Cause = INDEX_NONE;
}

void FWorldBuilderTriggerRunner::SetVariable(const int32 Id, const int64 Value)
{
	int32* const Held = M_Variables.Find(Id);
	if (not Held)
	{
		return;
	}
	const int32 Before = *Held;
	*Held = WorldBuilderVariables::KeepWithinLimits(Value);
	M_World.Report(FString::Printf(TEXT("variable %d is %d"), Id, *Held));
	for (int32 Trigger = 0; Trigger < M_Triggers.Num(); ++Trigger)
	{
		const TArray<FWorldBuilderStatement>& Events = M_Triggers[Trigger].Events;
		for (int32 Index = 0; M_States[Trigger].bIsOn && Index < Events.Num(); ++Index)
		{
			const FWorldBuilderStatement& Event = Events[Index];
			const bool bIsReached = Event.Kind == EWorldBuilderStatementKind::VariableReaches && Event.VariableId == Id
				&& WorldBuilderTriggerRunnerPrivate::GetIsRight(*Held, Event.Compare, Event.Value)
				&& not WorldBuilderTriggerRunnerPrivate::GetIsRight(Before, Event.Compare, Event.Value);
			M_States[Trigger].Events[Index].bIsReached |= bIsReached;
		}
	}
}

void FWorldBuilderTriggerRunner::RunAction(const int32 Trigger, const EWorldBuilderTriggerPart Part, const int32 Action)
{
	const FWorldBuilderStatement& Statement = M_Triggers[Trigger].GetStatements(EWorldBuilderStatementRole::Action, Part)[Action];
	const int32 Other = FindTrigger(Statement.TriggerId);
	switch (Statement.Kind)
	{
	case EWorldBuilderStatementKind::RunTrigger:
		if (M_States.IsValidIndex(Other))
		{
			M_Calls.Add(Other);
		}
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
	if (GetIsOrder(Statement.Kind) && WorldBuilderFields::GetIsJustCreated(EWorldBuilderField::Attackers, Statement.TargetKey))
	{
		Statement.TargetKey = State.JustCreated;
		if (Statement.TargetKey == INDEX_NONE)
		{
			M_World.Report(FString::Printf(TEXT("trigger %d has created no units to give orders to"), Trigger));
			return;
		}
	}
	if (not TryNameCause(Statement, State.Cause))
	{
		M_World.Report(FString::Printf(TEXT("trigger %d was set off by no unit"), Trigger));
		return;
	}
	const int32 Units = M_World.Execute(Trigger, FWorldBuilderTrigger::GetActionNumber(Part, Action), Statement);
	if (Statement.Kind == EKind::CreateUnits || Statement.Kind == EKind::SendForce)
	{
		State.JustCreated = Units;
	}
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
	return M_Triggers.IndexOfByPredicate([Id](const FWorldBuilderTrigger& Trigger) { return Trigger.Id == Id; });
}
