// Copyright (C) Bas Blokzijl - All rights reserved.

// Numbers that a line works out while the match runs, and the timers.

#include "WorldBuilderTriggerRunner.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"

FWorldBuilderStatement FWorldBuilderTriggerRunner::Calculate(const FWorldBuilderStatement& Statement, const FOrigin& Origin,
                                                             FRandomStream& Luck) const
{
	return WorldBuilderNumbers::Fill(Statement, [this, &Origin, &Luck](const FWorldBuilderStatement& Source)
	{
		return GetNumber(Source, Origin, Luck);
	});
}

FWorldBuilderStatement FWorldBuilderTriggerRunner::CalculateEvent(const int32 Trigger, const int32 Event) const
{
	const int32 Draws = M_States[Trigger].Events[Event].Draws;
	const uint32 Seed = HashCombine(HashCombine(GetTypeHash(M_Seed), GetTypeHash(Trigger)), HashCombine(GetTypeHash(Event), GetTypeHash(Draws)));
	FRandomStream Luck(static_cast<int32>(Seed));
	return Calculate(M_Triggers[Trigger].Events[Event], FOrigin(), Luck);
}

double FWorldBuilderTriggerRunner::GetNumber(const FWorldBuilderStatement& Source, const FOrigin& Origin, FRandomStream& Luck) const
{
	using EKind = EWorldBuilderStatementKind;
	FWorldBuilderStatement Named = Source;
	if (not WorldBuilderStatements::GetIsComplete(Source) || not NameValues(Named, Origin).IsEmpty())
	{
		return 0.0;
	}
	switch (Source.Kind)
	{
	case EKind::FixedNumber: return Named.Value;
	case EKind::NumberInVariable: return GetVariable(Named.VariableId);
	case EKind::RandomNumber: return Luck.RandRange(FMath::Min(Named.Value, Named.SecondValue), FMath::Max(Named.Value, Named.SecondValue));
	case EKind::NumberOfUnits:
	case EKind::NumberOfUnitType: return CountUnitsOf(Named);
	case EKind::NumberOfMatching: return M_World.CountMatching(Named.Place.RegionKey, Named.Place);
	case EKind::NumberInStorage: return M_World.GetResource(Named.Resource, Named.Side);
	case EKind::NumberByDifficulty:
	{
		constexpr int32 Last = UE_ARRAY_COUNT(Named.DifficultyValues) - 1;
		return Named.DifficultyValues[FMath::Clamp(static_cast<int32>(M_World.GetDifficulty()), 0, Last)];
	}
	case EKind::NumberOfSeconds: return FMath::FloorToDouble(M_Seconds);
	case EKind::NumberOfTimer: return GetSecondsOf(Named.VariableId, Named.TimerPart);
	case EKind::NumberOfRuns: return GetRuns(FindTrigger(Named.TriggerId));
	case EKind::NumberOfRound: return Origin.Loops.IsEmpty() ? 0 : Origin.Loops.Last().Round;
	default: return 0.0;
	}
}

// ---------------------------------------------------------------------------------------------------------- Timers

void FWorldBuilderTriggerRunner::AdvanceTimers(const double PassedSeconds)
{
	for (TPair<int32, FTimerState>& Each : M_Timers)
	{
		if (Each.Value.State == EWorldBuilderTimerState::Running)
		{
			AdvanceTimer(Each.Value, PassedSeconds);
		}
	}
}

void FWorldBuilderTriggerRunner::AdvanceTimer(FTimerState& Timer, const double PassedSeconds)
{
	// A wait that began together with the timer ends in the same look, whatever the sums have rounded.
	constexpr double SameMoment = 0.0001;
	Timer.Left -= PassedSeconds;
	Timer.Passed += PassedSeconds;
	if (Timer.Left <= SameMoment)
	{
		Timer.Left = FMath::Min(Timer.Left, 0.0);
		EndTimer(Timer, Timer.bRepeats ? 1 + FMath::FloorToInt32(-Timer.Left / Timer.Length) : 1);
	}
}

void FWorldBuilderTriggerRunner::PauseTimer(FTimerState& Timer, const bool bPauses, const double Late)
{
	const EWorldBuilderTimerState Wanted = bPauses ? EWorldBuilderTimerState::Paused : EWorldBuilderTimerState::Running;
	if (Timer.State == Wanted)
	{
		return;
	}
	Timer.State = Wanted;
	if (not bPauses)
	{
		AdvanceTimer(Timer, Late);
		return;
	}
	// This look has already taken all of its time.
	const double TooMuch = FMath::Min(Late, Timer.Passed);
	Timer.Passed -= TooMuch;
	Timer.Left += TooMuch;
}

void FWorldBuilderTriggerRunner::EndTimer(FTimerState& Timer, const int32 Times)
{
	Timer.Ends += Times;
	if (not Timer.bRepeats)
	{
		Timer.State = EWorldBuilderTimerState::Stopped;
		Timer.Left = 0.0;
		return;
	}
	// What was too much belongs to the next time, so that it does not run late more and more.
	const double TooMuch = FMath::Fmod(-Timer.Left, Timer.Length);
	Timer.Left = Timer.Length - TooMuch;
	Timer.Passed = TooMuch;
}

EWorldBuilderTimerState FWorldBuilderTriggerRunner::GetTimerState(const int32 Id) const
{
	return M_Timers.FindRef(Id).State;
}

int32 FWorldBuilderTriggerRunner::GetSecondsOf(const int32 Id, const EWorldBuilderTimerPart Part) const
{
	const FTimerState Timer = M_Timers.FindRef(Id);
	if (Timer.State == EWorldBuilderTimerState::Stopped)
	{
		return 0;
	}
	return Part == EWorldBuilderTimerPart::Left ? FMath::CeilToInt32(Timer.Left) : FMath::FloorToInt32(Timer.Passed);
}

bool FWorldBuilderTriggerRunner::TryRunTimer(const FWorldBuilderStatement& Statement, const double Late)
{
	using EKind = EWorldBuilderStatementKind;
	using EState = EWorldBuilderTimerState;
	const bool bIsOfTimer = Statement.Kind == EKind::StartTimer || Statement.Kind == EKind::ControlTimer
		|| Statement.Kind == EKind::AddTimerTime || Statement.Kind == EKind::HideTimer;
	FTimerState* const Timer = bIsOfTimer ? M_Timers.Find(Statement.VariableId) : nullptr;
	if (not Timer)
	{
		return bIsOfTimer;
	}
	const auto Begin = [Timer, Late]
	{
		// After a wait it counts from the end of that wait, as the next wait does.
		Timer->State = EState::Running;
		Timer->Passed = FMath::Clamp(Late, 0.0, Timer->Length);
		Timer->Left = Timer->Length - Timer->Passed;
	};
	switch (Statement.Kind)
	{
	case EKind::StartTimer:
		Timer->Length = FMath::Max(static_cast<double>(Statement.Seconds), 1.0);
		Timer->bRepeats = Statement.TimerRepeat == EWorldBuilderTimerRepeat::Again;
		Begin();
		break;
	case EKind::AddTimerTime:
		if (Timer->State == EState::Stopped)
		{
			break;
		}
		Timer->Left = FMath::Min(Timer->Left + Statement.Value, static_cast<double>(WorldBuilderTriggerLimits::MaxSeconds));
		if (Timer->Left <= 0.0)
		{
			constexpr int32 Once = 1;
			EndTimer(*Timer, Once);
		}
		break;
	case EKind::HideTimer:
		M_Clocks.RemoveAll([&Statement](const FTimerClock& Clock) { return Clock.Id == Statement.VariableId; });
		break;
	default:
		if (Statement.TimerOrder == EWorldBuilderTimerOrder::Restart && Timer->Length > 0.0)
		{
			Begin();
		}
		else if (Statement.TimerOrder == EWorldBuilderTimerOrder::Stop)
		{
			Timer->State = EState::Stopped;
		}
		else if (Timer->State != EState::Stopped && Statement.TimerOrder != EWorldBuilderTimerOrder::Restart)
		{
			PauseTimer(*Timer, Statement.TimerOrder == EWorldBuilderTimerOrder::Pause, FMath::Max(Late, 0.0));
		}
		break;
	}
	M_World.Report(FString::Printf(TEXT("timer %d: state %d, %.0f s left"), Statement.VariableId, static_cast<int32>(Timer->State), Timer->Left));
	return true;
}

TArray<FWorldBuilderShownTimer> FWorldBuilderTriggerRunner::ListShownTimers() const
{
	// More do not fit below each other on the screen.
	constexpr int32 MaxShown = 6;
	TArray<FWorldBuilderShownTimer> Shown;
	for (const FTimerClock& Clock : M_Clocks)
	{
		if (Shown.Num() < MaxShown && GetTimerState(Clock.Id) != EWorldBuilderTimerState::Stopped)
		{
			FWorldBuilderShownTimer& Timer = Shown.AddDefaulted_GetRef();
			Timer.Id = Clock.Id;
			Timer.Title = Clock.Title;
			Timer.Seconds = GetSecondsOf(Clock.Id, Clock.Part);
		}
	}
	return Shown;
}
