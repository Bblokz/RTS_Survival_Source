// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveProgress.h"

void FWorldBuilderObjectiveProgress::Count(const float Minutes, const float PassedSeconds)
{
	constexpr float SecondsPerMinute = 60.f;
	Seconds += PassedSeconds;
	Left = FMath::Max(Done, FMath::CeilToInt32(Minutes * SecondsPerMinute - Seconds));
}

void FWorldBuilderObjectiveProgress::Begin(const FWorldBuilderObjectiveSight& Sight)
{
	Left = 1;
	bHadTargets = Sight.Targets > 0 || Sight.LostTargets > 0;
	// When all of them are gone by now the objective is lost, not safe.
	LostBefore = Sight.Targets > 0 ? Sight.LostTargets : 0;
}

void FWorldBuilderObjectiveProgress::Begin(const FWorldBuilderObjective& Objective, const FWorldBuilderObjectiveSight& Sight)
{
	Begin(Sight);
	constexpr float NoTime = 0.f;
	FWorldBuilderObjectiveProgress Next = *this;
	Next.Advance(Objective, Sight, NoTime);
	Left = Next.Left > Done ? Next.Left : Left;
}

void FWorldBuilderObjectiveProgress::AdvanceTargets(const FWorldBuilderObjective& Objective, const FWorldBuilderObjectiveSight& Sight,
                                                    const float PassedSeconds)
{
	bHadTargets |= Sight.Targets > 0 || Sight.LostTargets > 0;
	if (Objective.Kind == EWorldBuilderObjectiveKind::Destroy)
	{
		Left = bHadTargets ? Sight.Targets : 1;
		return;
	}
	if (Objective.GetCanBeDone())
	{
		Count(Objective.Minutes, bHadTargets ? PassedSeconds : 0.f);
		return;
	}
	Left = FMath::Max(Sight.Targets, 1);
}

void FWorldBuilderObjectiveProgress::Advance(const FWorldBuilderObjective& Objective, const FWorldBuilderObjectiveSight& Sight,
                                             const float PassedSeconds)
{
	if (Left == Done || Left == Lost || Left == Waiting)
	{
		return;
	}
	// One that fell before and has come back can fall again.
	LostBefore = FMath::Min(LostBefore, Sight.LostTargets);
	const bool bIsProtecting = Objective.Kind == EWorldBuilderObjectiveKind::Protect;
	if (bIsProtecting && Sight.LostTargets > LostBefore)
	{
		Left = Lost;
		return;
	}
	switch (Objective.Kind)
	{
	case EWorldBuilderObjectiveKind::Destroy:
	case EWorldBuilderObjectiveKind::Protect:
		AdvanceTargets(Objective, Sight, PassedSeconds);
		break;
	case EWorldBuilderObjectiveKind::ByTrigger:
		// Only its trigger ends it.
		break;
	case EWorldBuilderObjectiveKind::Reach:
		Left = Sight.PlayerUnits > 0 ? Done : 1;
		break;
	case EWorldBuilderObjectiveKind::Hold:
		Count(Objective.Minutes, Sight.PlayerUnits > 0 && Sight.EnemyUnits == 0 ? PassedSeconds : 0.f);
		break;
	default:
		Count(Objective.Minutes, PassedSeconds);
		break;
	}
}

EWorldBuilderOutcome WorldBuilderObjectives::GetOutcome(const TArray<FWorldBuilderObjective>& Objectives,
                                                        const TArray<int32>& Left)
{
	if (Objectives.IsEmpty() || Left.Num() != Objectives.Num())
	{
		return EWorldBuilderOutcome::Open;
	}
	bool bHasDone = false;
	bool bHasOpen = false;
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		if (Objectives[Index].bIsBonus)
		{
			continue;
		}
		if (Left[Index] == FWorldBuilderObjectiveProgress::Lost)
		{
			return EWorldBuilderOutcome::Lost;
		}
		const bool bIsDone = Left[Index] == FWorldBuilderObjectiveProgress::Done;
		bHasDone |= bIsDone;
		bHasOpen |= Objectives[Index].GetCanBeDone() && not bIsDone;
	}
	return bHasDone && not bHasOpen ? EWorldBuilderOutcome::Won : EWorldBuilderOutcome::Open;
}
