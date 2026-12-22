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
	void InitObjective(const FText& Title, const FText& Rule);
	/** @param Progress Shown behind the title; may be empty. */
	void ShowProgress(const FText& Progress);
	/** Takes the plate away; does nothing the second time. */
	void Finish(bool bIsDone);

private:
	FText M_Title;
	FText M_Rule;
};
