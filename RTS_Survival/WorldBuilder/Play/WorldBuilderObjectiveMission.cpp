// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveMission.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectiveMission"

void UWorldBuilderObjectiveMission::InitObjective(const FText& Title, const FText& Rule, const bool bIsBonus)
{
	MissionWidgetState.ObjectiveType = bIsBonus ? EMissionObjectiveType::Bonus : EMissionObjectiveType::Major;
	M_Title = Title;
	M_Rule = Rule;
	MissionWidgetState.MissionTitle = Title;
	MissionWidgetState.MissionDescription = Rule;
}

void UWorldBuilderObjectiveMission::ShowProgress(const FText& Progress)
{
	M_Progress = Progress;
	RefreshTexts();
}

void UWorldBuilderObjectiveMission::SetTitle(const FText& Title)
{
	M_Title = Title;
	RefreshTexts();
}

void UWorldBuilderObjectiveMission::SetRule(const FText& Rule)
{
	M_Rule = Rule;
	RefreshTexts();
}

void UWorldBuilderObjectiveMission::RefreshTexts()
{
	const FText Title = M_Progress.IsEmpty() ? M_Title : FText::Format(LOCTEXT("Progress", "{0} ({1})"), M_Title, M_Progress);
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
