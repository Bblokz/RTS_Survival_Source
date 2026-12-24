// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "WorldBuilderMissionSubsystem.h"

// What the players see and what changes while they see it: icons that follow units, the clock, the light and routes.

namespace WorldBuilderShownPrivate
{
	void AddPlace(TArray<int32>& Numbers, const FVector2D& Place)
	{
		Numbers.Add(FMath::RoundToInt32(Place.X));
		Numbers.Add(FMath::RoundToInt32(Place.Y));
	}
}

void FWorldBuilderTriggerWorld::MarkTarget(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement)
{
	// The same action again takes its icon along, and nothing gets two icons.
	const TArray<int32> Nowhere;
	for (int32 Index = M_Marks.Num() - 1; Index >= 0; --Index)
	{
		const bool bIsSameAction = M_Marks[Index].Trigger == Trigger && M_Marks[Index].Action == Action;
		if (bIsSameAction || M_Marks[Index].TargetKey == Statement.TargetKey)
		{
			ShowMark(M_Marks[Index], Nowhere);
			M_Marks.RemoveAt(Index);
		}
	}
	if (Statement.Kind == EWorldBuilderStatementKind::UnmarkTarget)
	{
		return;
	}
	const FMark& Mark = M_Marks.Add_GetRef({Trigger, Action, Statement.TargetKey, Statement.Icon});
	const TArray<int32> Place = FindMarkedPlace(Mark.TargetKey);
	if (M_Mission.bM_IsCoop)
	{
		constexpr bool bStays = true;
		M_ShownActions.Add(Trigger, Action, bStays, M_Mission.GetWorld()->GetTimeSeconds(), Place);
		return;
	}
	ShowMark(Mark, Place);
}

TArray<int32> FWorldBuilderTriggerWorld::FindMarkedPlace(const int32 TargetKey) const
{
	TArray<int32> Place;
	for (AActor* const Unit : M_Mission.GetActors(TargetKey))
	{
		if (RTSFunctionLibrary::RTSIsValid(Unit))
		{
			WorldBuilderShownPrivate::AddPlace(Place, GetPlaceOf(*Unit));
			break;
		}
	}
	return Place;
}

void FWorldBuilderTriggerWorld::ShowMark(const FMark& Mark, const TArray<int32>& Place)
{
	if (M_Mission.bM_IsCoop)
	{
		M_ShownActions.Refresh(Mark.Trigger, Mark.Action, Place);
		return;
	}
	WorldBuilderTriggerEffects::ShowMark(*M_Mission.GetWorld(), Mark.Trigger, Mark.Action, Mark.Icon, Place);
}

void FWorldBuilderTriggerWorld::AdvanceMarks()
{
	for (int32 Index = M_Marks.Num() - 1; Index >= 0; --Index)
	{
		const int32 Key = M_Marks[Index].TargetKey;
		const TArray<int32> Place = FindMarkedPlace(Key);
		ShowMark(M_Marks[Index], Place);
		// A force can come again, but what set a trigger off never does.
		const FCause* const Cause = M_Causes.Find(Key);
		const bool bCanGrow = Cause && M_Mission.GetWorld()->GetTimeSeconds() < Cause->LastUnitSeconds;
		if (Place.IsEmpty() && Cause && not bCanGrow)
		{
			M_Marks.RemoveAt(Index);
		}
	}
}

void FWorldBuilderTriggerWorld::NoteRunning(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement)
{
	const bool bIsLight = Statement.Kind == EWorldBuilderStatementKind::ChangeLight;
	const bool bStarts = bIsLight || Statement.Kind == EWorldBuilderStatementKind::ShowCountdown;
	if (not bStarts && Statement.Kind != EWorldBuilderStatementKind::HideCountdown)
	{
		return;
	}
	TOptional<FRunning>& Running = bIsLight ? M_LightChange : M_Countdown;
	if (Running.IsSet())
	{
		// Somebody who comes later must not see the old clock, and gets the old light at once.
		M_ShownActions.RefreshLast(Running->Trigger, Running->Action, 0);
		Running.Reset();
	}
	if (bStarts)
	{
		Running = FRunning{Trigger, Action, M_Mission.GetWorld()->GetTimeSeconds() + Statement.Seconds};
	}
}

void FWorldBuilderTriggerWorld::AdvanceRunning(TOptional<FRunning>& Running)
{
	if (not Running.IsSet())
	{
		return;
	}
	const double Left = Running->EndSeconds - M_Mission.GetWorld()->GetTimeSeconds();
	M_ShownActions.RefreshLast(Running->Trigger, Running->Action, FMath::Max(FMath::CeilToInt32(Left), 0));
	if (Left <= 0.0)
	{
		Running.Reset();
	}
}

TArray<int32> FWorldBuilderTriggerWorld::ListRoute(const int32 Force) const
{
	const FWorldBuilderDocument& Map = *M_Mission.M_Document;
	const FWorldBuilderGroup* const Group = Map.Mission.FindGroup(Force);
	TArray<int32> Numbers;
	if (not Group || not Group->GetHasWay())
	{
		return Numbers;
	}
	TArray<FVector2D> Stops = {Group->Position};
	const auto AddStop = [&Stops](const FVector2D& Stop)
	{
		constexpr double ShortestCm = 100.0;
		if (FVector2D::Distance(Stops.Last(), Stop) > ShortestCm)
		{
			Stops.Add(Stop);
		}
	};
	for (const FWorldBuilderStop& Stop : Group->Route)
	{
		AddStop(Stop.Position);
	}
	const bool bGoesToBase = Group->Type == EWorldBuilderGroupType::AttackWave && Group->bGoToPlayerBase;
	if (bGoesToBase && not Map.Header.Starts.IsEmpty())
	{
		AddStop(Map.Header.Starts[0].Position);
	}
	if (Stops.Num() < 2)
	{
		return Numbers;
	}
	for (const FVector2D& Stop : Stops)
	{
		WorldBuilderShownPrivate::AddPlace(Numbers, Stop);
	}
	return Numbers;
}
