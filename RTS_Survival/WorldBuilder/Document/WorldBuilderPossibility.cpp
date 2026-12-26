// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPossibility.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderBlocks.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderObjectiveTrigger.h"
#include "WorldBuilderStatementTable.h"

namespace WorldBuilderPossibilityPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	// Main, Complete and Fail of every trigger.
	constexpr int32 PartsPerTrigger = static_cast<int32>(EWorldBuilderTriggerPart::Count);

	/** @return The conditions of a block that has some. */
	TConstArrayView<FWorldBuilderStatement> GetConditions(const TArray<FWorldBuilderStatement>& Actions, const int32 Opener)
	{
		const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::Find(Actions, Opener);
		const int32 Behind = FMath::Min(Block.Then, Actions.Num());
		return MakeArrayView(Actions).Slice(Opener + 1, FMath::Max(Behind - Opener - 1, 0));
	}

	bool GetNeedsAll(const FWorldBuilderStatement& Opener) { return Opener.Needs == EWorldBuilderNeeds::AllConditions; }
}

FWorldBuilderPossibility::FWorldBuilderPossibility(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index,
                                                   const TOptional<ERTSGameDifficulty>& Difficulty)
	: M_Mission(Mission)
	  , M_Index(Index)
	  , M_Difficulty(Difficulty)
{
	M_Possible.Init(false, Mission.Triggers.Num() * WorldBuilderPossibilityPrivate::PartsPerTrigger);
	FindAll([this](const int32 Place)
	{
		const bool bHasMore = FindMore(Place);
		return FindReached(Place) || bHasMore;
	});
}

FWorldBuilderPossibility::FWorldBuilderPossibility(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index,
                                                   const TArray<bool>& Possible)
	: M_Mission(Mission)
	  , M_Index(Index)
	  , M_Possible(Possible)
{
	FindAll([this](const int32 Place) { return FindReached(Place); });
}

void FWorldBuilderPossibility::FindAll(const TFunctionRef<bool(int32 Place)> FindMoreOf)
{
	const int32 Triggers = M_Mission.Triggers.Num();
	M_Askers.SetNum(Triggers);
	TArray<bool> IsInLine;
	IsInLine.Init(true, Triggers);
	TArray<int32> Waiting;
	for (int32 Place = 0; Place < Triggers; ++Place)
	{
		Waiting.Add(Place);
	}
	// What is possible stays so, and each trigger can only find more a few times, so this ends.
	for (int32 Next = 0; Next < Waiting.Num(); ++Next)
	{
		M_Asker = Waiting[Next];
		IsInLine[M_Asker] = false;
		if (not FindMoreOf(M_Asker))
		{
			continue;
		}
		for (const int32 Asker : M_Askers[M_Asker])
		{
			if (not IsInLine[Asker])
			{
				IsInLine[Asker] = true;
				Waiting.Add(Asker);
			}
		}
	}
	M_Asker = INDEX_NONE;
	M_Askers.Empty();
}

FIntVector FWorldBuilderPossibility::GetIdOf(const FWorldBuilderTriggerIndex::FCause& Cause)
{
	return FIntVector(Cause.Trigger, static_cast<int32>(Cause.Part), Cause.Line);
}

bool FWorldBuilderPossibility::FindReached(const int32 Place)
{
	const int32 Before = M_Reached.Num();
	const FWorldBuilderTrigger& Trigger = M_Mission.Triggers[Place];
	// Where the match gets stuck. It does not get to the lines below that in the same block either.
	TOptional<FIntVector> Stuck;
	for (const FWorldBuilderTriggerIndex::FCause& Cause : M_Index.GetHidden(Place))
	{
		if (M_Reached.Contains(GetIdOf(Cause)))
		{
			continue;
		}
		const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(EWorldBuilderStatementRole::Action, Cause.Part);
		const int32 Outer = WorldBuilderBlocks::FindOuter(Actions, Cause.Line);
		const int32 First = Outer == INDEX_NONE ? 0 : WorldBuilderBlocks::FindFirstBeside(Actions, Outer, Cause.Line);
		const FIntVector Beside(static_cast<int32>(Cause.Part), Outer, First);
		if (Stuck && Stuck.GetValue() == Beside)
		{
			continue;
		}
		if (GetCanReach(Trigger, Actions, Cause.Line, INDEX_NONE))
		{
			M_Reached.Add(GetIdOf(Cause));
			continue;
		}
		Stuck = Beside;
	}
	return M_Reached.Num() > Before;
}

bool FWorldBuilderPossibility::FindMore(const int32 Place)
{
	const int32 Triggers = M_Mission.Triggers.Num();
	bool bHasMore = false;
	const auto Look = [this, &bHasMore](const int32 At, const TFunctionRef<bool()> GetCan)
	{
		const bool bIsNew = not M_Possible[At] && GetCan();
		M_Possible[At] |= bIsNew;
		bHasMore |= bIsNew;
	};
	Look(Place, [&] { return GetCanHappen(M_Mission.Triggers[Place]); });
	for (const EPart Part : {EPart::Complete, EPart::Fail})
	{
		Look(static_cast<int32>(Part) * Triggers + Place, [&] { return GetCanBranchHappen(Place, Part); });
	}
	return bHasMore;
}

bool FWorldBuilderPossibility::GetIsPartPossible(const int32 Trigger, const EPart Part) const
{
	if (M_Asker != INDEX_NONE && M_Askers.IsValidIndex(Trigger))
	{
		M_Askers[Trigger].Add(M_Asker);
	}
	return WorldBuilderTriggers::GetIsPartPossible(M_Mission, M_Possible, Trigger, Part);
}

bool FWorldBuilderPossibility::GetIsCausedBy(const EWorldBuilderStatementKind Action, const int32 Key) const
{
	return Algo::AnyOf(M_Index.FindCauses(Action, Key), [this](const FWorldBuilderTriggerIndex::FCause& Cause)
	{
		return GetIsPartPossible(Cause.Trigger, Cause.Part) && (Cause.bIsAlwaysReached || M_Reached.Contains(GetIdOf(Cause)));
	});
}

bool FWorldBuilderPossibility::GetCanForceCome(const int32 GroupKey) const
{
	return M_Index.FindCauses(EWorldBuilderStatementKind::SendForce, GroupKey).IsEmpty()
		|| GetIsCausedBy(EWorldBuilderStatementKind::SendForce, GroupKey);
}

bool FWorldBuilderPossibility::GetCanObjectiveStart(const int32 Objective) const
{
	const int32 Decider = M_Index.FindDecider(Objective);
	if (Decider != INDEX_NONE && GetIsPartPossible(Decider, EPart::Main))
	{
		return true;
	}
	const bool bIsHeld = (Decider != INDEX_NONE && M_Mission.Triggers[Decider].bIsEnabled)
		|| not M_Index.FindCauses(EWorldBuilderStatementKind::StartObjective, Objective).IsEmpty();
	return not bIsHeld || GetIsCausedBy(EWorldBuilderStatementKind::StartObjective, Objective);
}

bool FWorldBuilderPossibility::GetCanObjectiveEnd(const int32 Objective, const bool bIsDone) const
{
	using namespace WorldBuilderPossibilityPrivate;
	if (not M_Mission.Objectives.IsValidIndex(Objective))
	{
		return false;
	}
	if (GetIsCausedBy(bIsDone ? EKind::CompleteObjective : EKind::FailObjective, Objective))
	{
		return true;
	}
	const FWorldBuilderObjective& Goal = M_Mission.Objectives[Objective];
	if (Goal.Kind == EWorldBuilderObjectiveKind::ByTrigger)
	{
		return M_Index.FindDecider(Objective) != INDEX_NONE
			&& GetIsCausedBy(bIsDone ? EKind::CompleteThisObjective : EKind::FailThisObjective, Objective);
	}
	// Buildings to protect without a time are only safe when the match is over, and only they can be lost.
	const bool bCanEnd = bIsDone ? Goal.GetCanBeDone() : Goal.Kind == EWorldBuilderObjectiveKind::Protect;
	return bCanEnd && GetCanObjectiveStart(Objective);
}

bool FWorldBuilderPossibility::GetIsTriggerPossible(const int32 Id) const
{
	const int32 Place = M_Index.FindTrigger(Id);
	return Place != INDEX_NONE && GetIsPartPossible(Place, EPart::Main);
}

bool FWorldBuilderPossibility::GetIsPossible(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
                                             const bool bIsCalled) const
{
	using namespace WorldBuilderPossibilityPrivate;
	if (not WorldBuilderStatements::GetIsComplete(Statement))
	{
		return false;
	}
	if (Statement.Kind == EKind::DifficultyIsAtLeast && M_Difficulty)
	{
		return (M_Difficulty.GetValue() >= Statement.Difficulty) != Statement.bIsNegated;
	}
	if (Statement.bIsNegated)
	{
		// What must not be true can always be so at some moment.
		return true;
	}
	return Statement.Kind == EKind::EventWas ? not bIsCalled && GetCanEventCome(Trigger, Statement.EventId) : GetIsFactPossible(Statement);
}

bool FWorldBuilderPossibility::GetIsFactPossible(const FWorldBuilderStatement& Statement) const
{
	using namespace WorldBuilderPossibilityPrivate;
	if (Statement.TargetKey >= WorldBuilderFields::Cause)
	{
		return true;
	}
	switch (Statement.Kind)
	{
	case EKind::TargetDestroyed:
	case EKind::TargetIsAlive:
	case EKind::TargetIsDestroyed:
	case EKind::ForceArrived:
	case EKind::TargetWeakened:
	case EKind::TargetIsWeakened:
	case EKind::TargetFights:
	case EKind::TargetIsFighting:
		return GetCanForceCome(Statement.TargetKey);
	case EKind::ObjectiveCompleted:
	case EKind::ObjectiveIsDone:
		return GetCanObjectiveEnd(Statement.Objective, true);
	case EKind::ObjectiveFailed:
		return GetCanObjectiveEnd(Statement.Objective, false);
	case EKind::ObjectiveIsOpen:
		return GetCanObjectiveStart(Statement.Objective);
	case EKind::TriggerRan:
	case EKind::TriggerHasRun:
		return GetIsTriggerPossible(Statement.TriggerId);
	default:
		return true;
	}
}

bool FWorldBuilderPossibility::GetCanEventCome(const FWorldBuilderTrigger& Trigger, const int32 EventId) const
{
	return Trigger.Events.ContainsByPredicate([this, &Trigger, EventId](const FWorldBuilderStatement& Event)
	{
		return Event.EventId == EventId && Event.bIsEnabled && GetIsPossible(Trigger, Event);
	});
}

bool FWorldBuilderPossibility::GetCanHold(const FWorldBuilderTrigger& Trigger, const TConstArrayView<FWorldBuilderStatement> Conditions,
                                          const bool bNeedsAll, const bool bIsCalled) const
{
	int32 Asked = 0;
	int32 Held = 0;
	for (const FWorldBuilderStatement& Condition : Conditions)
	{
		Asked += Condition.bIsEnabled ? 1 : 0;
		Held += Condition.bIsEnabled && GetIsPossible(Trigger, Condition, bIsCalled) ? 1 : 0;
	}
	return Asked == 0 || (bNeedsAll ? Held == Asked : Held > 0);
}

bool FWorldBuilderPossibility::GetSurelyHold(const TConstArrayView<FWorldBuilderStatement> Conditions, const bool bNeedsAll) const
{
	int32 Asked = 0;
	int32 Sure = 0;
	for (const FWorldBuilderStatement& Condition : Conditions)
	{
		const bool bIsSure = M_Difficulty && Condition.Kind == EWorldBuilderStatementKind::DifficultyIsAtLeast
			&& (M_Difficulty.GetValue() >= Condition.Difficulty) != Condition.bIsNegated;
		Asked += Condition.bIsEnabled ? 1 : 0;
		Sure += Condition.bIsEnabled && bIsSure ? 1 : 0;
	}
	return Asked == 0 || (bNeedsAll ? Sure == Asked : Sure > 0);
}

bool FWorldBuilderPossibility::GetCanStartOwnObjective(const FWorldBuilderTrigger& Trigger) const
{
	if (Trigger.Objective == INDEX_NONE)
	{
		return false;
	}
	const bool bStartsItself = M_Index.GetStartsItself(Trigger) && GetCanHold(Trigger, Trigger.Conditions, Trigger.bNeedsAllConditions);
	return bStartsItself || GetIsCausedBy(EWorldBuilderStatementKind::StartObjective, Trigger.Objective);
}

bool FWorldBuilderPossibility::GetCanHappen(const FWorldBuilderTrigger& Trigger) const
{
	using namespace WorldBuilderPossibilityPrivate;
	if (not Trigger.bIsEnabled)
	{
		return false;
	}
	const bool bIsOn = Trigger.bIsInitiallyOn || GetIsCausedBy(EKind::TurnTriggerOn, Trigger.Id);
	if (Trigger.bIsForObjective)
	{
		return bIsOn && GetCanStartOwnObjective(Trigger);
	}
	const bool bHasEvent = Algo::AnyOf(Trigger.Events, [this, &Trigger](const FWorldBuilderStatement& Event)
	{
		return Event.bIsEnabled && GetIsPossible(Trigger, Event);
	});
	if (bIsOn && bHasEvent && GetCanHold(Trigger, Trigger.Conditions, Trigger.bNeedsAllConditions))
	{
		return true;
	}
	// A trigger that is off ignores its events, but others can still run it.
	constexpr bool bIsCalled = true;
	return GetIsCausedBy(EKind::RunTrigger, Trigger.Id) && GetCanHold(Trigger, Trigger.Conditions, Trigger.bNeedsAllConditions, bIsCalled);
}

bool FWorldBuilderPossibility::GetCanBranchHappen(const int32 Place, const EPart Part) const
{
	const FWorldBuilderTrigger& Trigger = M_Mission.Triggers[Place];
	return Trigger.bIsForObjective && GetIsPartPossible(Place, EPart::Main) && WorldBuilderObjectiveTriggers::GetIsReady(Trigger, Part)
		&& GetCanHold(Trigger, Trigger.GetStatements(EWorldBuilderStatementRole::Condition, Part), Trigger.GetNeedsAll(Part));
}

bool FWorldBuilderPossibility::GetIsLeft(const FWorldBuilderTrigger& Trigger, const TArray<FWorldBuilderStatement>& Actions,
                                         const int32 Loop) const
{
	const int32 End = FMath::Min(WorldBuilderBlocks::Find(Actions, Loop).End, Actions.Num());
	for (int32 Line = Loop + 1; Line < End; ++Line)
	{
		const bool bLeaves = Actions[Line].Kind == EWorldBuilderStatementKind::LeaveLoop && WorldBuilderBlocks::FindLoop(Actions, Line) == Loop;
		if (bLeaves && WorldBuilderBlocks::GetIsLive(Actions, Line) && GetCanReach(Trigger, Actions, Line, Loop))
		{
			return true;
		}
	}
	return false;
}

bool FWorldBuilderPossibility::GetCanReach(const FWorldBuilderTrigger& Trigger, const TArray<FWorldBuilderStatement>& Actions, int32 Line,
                                           const int32 Within) const
{
	if (WorldBuilderBlocks::GetIsJumped(Actions, Line))
	{
		return false;
	}
	while (Line != INDEX_NONE && Line != Within)
	{
		const int32 Outer = WorldBuilderBlocks::FindOuter(Actions, Line);
		const int32 First = Outer == INDEX_NONE ? 0 : WorldBuilderBlocks::FindFirstBeside(Actions, Outer, Line);
		for (int32 Above = First; Above < Line; ++Above)
		{
			if (not WorldBuilderBlocks::GetIsOpener(Actions[Above].Kind))
			{
				continue;
			}
			if (not GetCanPass(Trigger, Actions, Above))
			{
				return false;
			}
			Above = WorldBuilderBlocks::Find(Actions, Above).End;
		}
		if (Outer != INDEX_NONE && not GetCanEnter(Trigger, Actions, Outer, Line))
		{
			return false;
		}
		Line = Outer;
	}
	return true;
}

bool FWorldBuilderPossibility::GetCanPass(const FWorldBuilderTrigger& Trigger, const TArray<FWorldBuilderStatement>& Actions,
                                          const int32 Opener) const
{
	using namespace WorldBuilderPossibilityPrivate;
	const FWorldBuilderStatement& Block = Actions[Opener];
	if (not Block.bIsEnabled)
	{
		return true;
	}
	switch (Block.Kind)
	{
	case EKind::WaitUntil:
		// Without a longest time it takes as long as it takes.
		return Block.Seconds > 0 || not Block.Numbers.IsEmpty() || GetCanHold(Trigger, GetConditions(Actions, Opener), GetNeedsAll(Block));
	case EKind::RepeatForever:
		return GetIsLeft(Trigger, Actions, Opener);
	case EKind::RepeatWhile:
		return GetIsLeft(Trigger, Actions, Opener) || not GetSurelyHold(GetConditions(Actions, Opener), GetNeedsAll(Block));
	default:
		return true;
	}
}

bool FWorldBuilderPossibility::GetCanEnter(const FWorldBuilderTrigger& Trigger, const TArray<FWorldBuilderStatement>& Actions,
                                           const int32 Opener, const int32 Line) const
{
	using namespace WorldBuilderPossibilityPrivate;
	const FWorldBuilderStatement& Block = Actions[Opener];
	if (Block.Kind != EKind::IfBlock && Block.Kind != EKind::RepeatWhile)
	{
		return true;
	}
	const TConstArrayView<FWorldBuilderStatement> Conditions = GetConditions(Actions, Opener);
	const bool bIsElse = Block.Kind == EKind::IfBlock && Line > WorldBuilderBlocks::Find(Actions, Opener).Else;
	return bIsElse ? not GetSurelyHold(Conditions, GetNeedsAll(Block)) : GetCanHold(Trigger, Conditions, GetNeedsAll(Block));
}
