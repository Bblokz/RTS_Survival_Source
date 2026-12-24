// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"

#include "WorldBuilderObjectiveMission.generated.h"

/**
 * @brief The plate of one objective of a custom mission map. UWorldBuilderMissionSubsystem judges the objective and tells
 * this plate how far it is.
 */
UCLASS()
class UWorldBuilderObjectiveMission : public UMissionBase
{
	GENERATED_BODY()

public:
	/** @param bIsBonus The plate then looks like that of an optional objective. */
	void InitObjective(const FText& Title, const FText& Rule, bool bIsBonus);
	/** @param Progress Shown behind the title; may be empty. */
	void ShowProgress(const FText& Progress);
	void SetTitle(const FText& Title);
	void SetRule(const FText& Rule);
	/** Takes the plate away; does nothing the second time. */
	void Finish(bool bIsDone);

private:
	void RefreshTexts();

	FText M_Title;
	FText M_Rule;
	FText M_Progress;
};
