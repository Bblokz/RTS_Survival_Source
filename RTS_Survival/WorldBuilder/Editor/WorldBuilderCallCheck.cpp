// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCallCheck.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"
#include "WorldBuilderTriggerEditor.h"

namespace WorldBuilderCallCheckPrivate
{
	using EKind = EWorldBuilderStatementKind;

	// Of a wait that only the match knows.
	constexpr float LongRest = WorldBuilderTriggerLimits::MaxPauseSeconds;

	/** @return How many seconds the lines between two others wait; the longest pause when nobody can tell. */
	float GetRest(const TArray<FWorldBuilderStatement>& Actions, const int32 After, const int32 Before)
	{
		float Rest = 0.f;
		for (int32 Line = After + 1; Line < Before; ++Line)
		{
			const FWorldBuilderStatement& Action = Actions[Line];
			const bool bIsWait = Action.Kind == EKind::Wait || Action.Kind == EKind::WaitUntil;
			if (not bIsWait || not WorldBuilderBlocks::GetIsLive(Actions, Line))
			{
				continue;
			}
			const int32 Loop = WorldBuilderBlocks::FindLoop(Actions, Line);
			const bool bCanTell = Action.Kind == EKind::Wait && Action.Numbers.IsEmpty() && Loop <= After;
			Rest += bCanTell ? Action.Seconds : LongRest;
		}
		return Rest;
	}

	/** @return The longest rest before one of the lines with which a trigger runs another. */
	float GetRestBeforeCall(const FWorldBuilderTrigger& Caller, const EWorldBuilderTriggerPart Part, const int32 CalledId)
	{
		const TArray<FWorldBuilderStatement>& Actions = Caller.GetStatements(EWorldBuilderStatementRole::Action, Part);
		float Rest = 0.f;
		for (int32 Line = 0; Line < Actions.Num(); ++Line)
		{
			if (Actions[Line].Kind == EKind::RunTrigger && Actions[Line].TriggerId == CalledId && WorldBuilderBlocks::GetIsLive(Actions, Line))
			{
				Rest = FMath::Max(Rest, GetRest(Actions, INDEX_NONE, Line));
			}
		}
		return Rest;
	}

	bool GetHasWayOut(const TArray<FWorldBuilderStatement>& Actions, const int32 Loop, const int32 End)
	{
		for (int32 Line = Loop + 1; Line < End; ++Line)
		{
			if (Actions[Line].Kind == EKind::LeaveLoop && WorldBuilderBlocks::FindLoop(Actions, Line) == Loop)
			{
				return true;
			}
		}
		return false;
	}

	/** @return Whether a loop around the line comes back to it within the pause. */
	bool GetIsRepeatedTooSoon(const TArray<FWorldBuilderStatement>& Actions, const int32 Line, const float Pause)
	{
		for (int32 Loop = WorldBuilderBlocks::FindLoop(Actions, Line); Loop != INDEX_NONE; Loop = WorldBuilderBlocks::FindLoop(Actions, Loop))
		{
			const int32 End = FMath::Min(WorldBuilderBlocks::Find(Actions, Loop).End, Actions.Num());
			const bool bIsOnce = Actions[Loop].Kind == EKind::RepeatTimes && Actions[Loop].Numbers.IsEmpty() && Actions[Loop].Number <= 1;
			if (not bIsOnce && not GetHasWayOut(Actions, Loop, End) && GetRest(Actions, Loop, End) < Pause)
			{
				return true;
			}
		}
		return false;
	}

	/** @return The line before it that runs the same trigger, or INDEX_NONE. Only one that surely runs too when this one does. */
	int32 FindCallBefore(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
	{
		for (int32 Above = Line - 1; Above >= 0; --Above)
		{
			const EKind Kind = Actions[Above].Kind;
			if (Kind == EKind::EndBlock || Kind == EKind::ElseBlock)
			{
				Above = WorldBuilderBlocks::FindAround(Actions, Above).If;
				continue;
			}
			if (Kind == EKind::RunTrigger && Actions[Above].bIsEnabled && Actions[Above].TriggerId == Actions[Line].TriggerId)
			{
				return Above;
			}
		}
		return INDEX_NONE;
	}
}

FWorldBuilderCallCheck::FWorldBuilderCallCheck(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index)
	: M_Mission(Mission)
	, M_Index(Index)
{
	for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		for (const FWorldBuilderTriggerIndex::FCause& Cause : Index.FindCauses(EWorldBuilderStatementKind::RunTrigger, Trigger.Id))
		{
			const FWorldBuilderTrigger& Caller = Mission.Triggers[Cause.Trigger];
			M_Followers.FindOrAdd(Caller.Id).Add(
				{Trigger.Id, WorldBuilderCallCheckPrivate::GetRestBeforeCall(Caller, Cause.Part, Trigger.Id)});
		}
		for (const int32 Listener : Index.FindListeners(Trigger.Id))
		{
			// It happens when the other one begins, so that one's waits do not count.
			M_Followers.FindOrAdd(Trigger.Id).Add({Listener, 0.f});
		}
	}
}

bool FWorldBuilderCallCheck::GetIsNew(const TArray<FStep>& Steps, const FStep& Step, TMap<int32, TArray<int32>>& Seen)
{
	// More ways to one trigger than this only cost time.
	constexpr int32 MostWays = 16;
	const TArray<int32>* const Ways = Seen.Find(Step.Id);
	if (not Ways)
	{
		return true;
	}
	const bool bIsWorse = Ways->ContainsByPredicate([&Steps, &Step](const int32 Way)
	{
		return Steps[Way].Rest >= Step.Rest && Steps[Way].Pause <= Step.Pause;
	});
	if (bIsWorse || Ways->Num() >= MostWays)
	{
		return false;
	}
	for (int32 Before = Step.Before; Before != INDEX_NONE; Before = Steps[Before].Before)
	{
		if (Steps[Before].Id == Step.Id)
		{
			// Another circle on the way; it is reported at its own triggers.
			return false;
		}
	}
	return true;
}

bool FWorldBuilderCallCheck::GetRunsItself(const FWorldBuilderTrigger& Trigger) const
{
	TArray<FStep> Steps = {{Trigger.Id, 0.f, 0.f, INDEX_NONE}};
	// The steps that lead to each trigger.
	TMap<int32, TArray<int32>> Seen;
	for (int32 Number = 0; Number < Steps.Num(); ++Number)
	{
		const FStep Step = Steps[Number];
		const int32 Place = M_Index.FindTrigger(Step.Id);
		const FWorldBuilderTrigger* const Next = Place == INDEX_NONE ? nullptr : &M_Mission.Triggers[Place];
		const TArray<FFollower>* const Following = M_Followers.Find(Step.Id);
		// One with a maximum number of runs ends every circle.
		if (not Next || not Next->bIsEnabled || Next->MaxRuns != WorldBuilderTriggerLimits::NoMaxRuns || not Following)
		{
			continue;
		}
		const float Pause = FMath::Max(Step.Pause, Next->PauseSeconds);
		for (const FFollower& Follower : *Following)
		{
			const FStep After = {Follower.Id, Step.Rest + Follower.Rest, Pause, Number};
			if (Follower.Id == Trigger.Id && After.Rest >= Pause)
			{
				return true;
			}
			if (Follower.Id != Trigger.Id && GetIsNew(Steps, After, Seen))
			{
				Seen.FindOrAdd(Follower.Id).Add(Steps.Add(After));
			}
		}
	}
	return false;
}

bool FWorldBuilderCallCheck::GetComesTooSoon(const FWorldBuilderTrigger& Called, const FWorldBuilderTrigger& Caller,
                                             const FWorldBuilderStatementPlace& Place)
{
	using namespace WorldBuilderCallCheckPrivate;
	if (not Called.GetCanRunAgain() || Called.bIsForObjective)
	{
		return false;
	}
	const TArray<FWorldBuilderStatement>& Actions = Caller.GetStatements(EWorldBuilderStatementRole::Action, Place.Part);
	const float Pause = Called.PauseSeconds;
	const int32 Before = FindCallBefore(Actions, Place.Index);
	const bool bIsJustCalled = Before != INDEX_NONE && GetRest(Actions, Before, Place.Index) < Pause;
	const bool bCallsItself = Called.Id == Caller.Id && GetRest(Actions, INDEX_NONE, Place.Index) < Pause;
	return bIsJustCalled || bCallsItself || GetIsRepeatedTooSoon(Actions, Place.Index, Pause);
}
