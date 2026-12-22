// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveProgress.h"

void FWorldBuilderObjectiveProgress::Count(const float Minutes, const float PassedSeconds)
{
	constexpr float SecondsPerMinute = 60.f;
	Seconds += PassedSeconds;
	Left = FMath::Max(Done, FMath::CeilToInt32(Minutes * SecondsPerMinute - Seconds));
}

void FWorldBuilderObjectiveProgress::Begin(const int32 LivingTargets)
{
	Left = 1;
	// Buildings to protect that are all gone by now count as lost, not as safe.
	TargetsAtStart = FMath::Max(LivingTargets, 1);
}

void FWorldBuilderObjectiveProgress::Advance(const FWorldBuilderObjective& Objective, const FWorldBuilderObjectiveSight& Sight,
                                             const float PassedSeconds)
{
	if (Left == Done || Left == Lost || Left == Waiting)
	{
		return;
	}
	const bool bIsProtecting = Objective.Kind == EWorldBuilderObjectiveKind::Protect;
	if (bIsProtecting && Sight.Targets < TargetsAtStart)
	{
		Left = Lost;
		return;
	}
	switch (Objective.Kind)
	{
	case EWorldBuilderObjectiveKind::Destroy:
		Left = Sight.Targets;
		break;
	case EWorldBuilderObjectiveKind::Reach:
		Left = Sight.PlayerUnits > 0 ? Done : 1;
		break;
	case EWorldBuilderObjectiveKind::Hold:
		Count(Objective.Minutes, Sight.PlayerUnits > 0 && Sight.EnemyUnits == 0 ? PassedSeconds : 0.f);
		break;
	case EWorldBuilderObjectiveKind::Protect:
		if (Objective.GetCanBeDone())
		{
			Count(Objective.Minutes, PassedSeconds);
			break;
		}
		Left = Sight.Targets;
		break;
	default:
		Count(Objective.Minutes, PassedSeconds);
		break;
	}
}

EWorldBuilderOutcome WorldBuilderObjectives::GetOutcome(const TArray<FWorldBuilderObjective>& Objectives,
                                                        const TArray<int32>& Left)
{
	if (Left.Contains(FWorldBuilderObjectiveProgress::Lost))
	{
		return EWorldBuilderOutcome::Lost;
	}
	if (Objectives.IsEmpty() || Left.Num() != Objectives.Num())
	{
		return EWorldBuilderOutcome::Open;
	}
	bool bHasDone = false;
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		const bool bIsDone = Left[Index] == FWorldBuilderObjectiveProgress::Done;
		bHasDone |= bIsDone;
		if (Objectives[Index].GetCanBeDone() && not bIsDone)
		{
			return EWorldBuilderOutcome::Open;
		}
	}
	return bHasDone ? EWorldBuilderOutcome::Won : EWorldBuilderOutcome::Open;
}
