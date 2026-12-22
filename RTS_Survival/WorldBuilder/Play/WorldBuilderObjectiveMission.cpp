// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveMission.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectiveMission"

void UWorldBuilderObjectiveMission::InitObjective(const FText& Title)
{
	MissionWidgetState.MissionTitle = Title;
	MissionWidgetState.MissionDescription = LOCTEXT("Description", "Destroy all enemy forces of this objective.");
}

void UWorldBuilderObjectiveMission::SetTargets(const TArray<AActor*>& Targets)
{
	TargetActors = Targets;
	bM_HasTargets = true;
}

void UWorldBuilderObjectiveMission::TickMission(const float DeltaTime)
{
	// The base class takes an empty list for a finished job.
	if (bM_HasTargets)
	{
		Super::TickMission(DeltaTime);
	}
}

void UWorldBuilderObjectiveMission::OnMissionComplete()
{
	Super::OnMissionComplete();
	OnCompleted.ExecuteIfBound();
}

#undef LOCTEXT_NAMESPACE
