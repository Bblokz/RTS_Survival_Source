// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveMission.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectiveMission"

void UWorldBuilderObjectiveMission::InitObjective(const FText& Title, const FText& Rule)
{
	M_Title = Title;
	M_Rule = Rule;
	MissionWidgetState.MissionTitle = Title;
	MissionWidgetState.MissionDescription = Rule;
}

void UWorldBuilderObjectiveMission::ShowProgress(const FText& Progress)
{
	const FText Title = Progress.IsEmpty() ? M_Title : FText::Format(LOCTEXT("Progress", "{0} ({1})"), M_Title, Progress);
	SetMissionObjectiveText(Title, M_Rule);
}

void UWorldBuilderObjectiveMission::Finish(const bool bIsDone)
{
	if (GetIsMissionComplete())
	{
		return;
	}
	if (bIsDone)
	{
		OnMissionComplete();
		return;
	}
	OnMissionFailed();
}

#undef LOCTEXT_NAMESPACE
