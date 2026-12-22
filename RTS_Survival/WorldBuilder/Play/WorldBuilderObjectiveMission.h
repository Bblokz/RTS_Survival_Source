// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/MissionClasses/KillActorsMission/KillActorsMission.h"

#include "WorldBuilderObjectiveMission.generated.h"

/**
 * @brief One objective of a custom mission map: destroy these units and buildings. It shows its plate from the start of
 * the match and waits for UWorldBuilderMissionSubsystem to hand it the targets, which load a little later.
 */
UCLASS()
class UWorldBuilderObjectiveMission : public UKillActorsMission
{
	GENERATED_BODY()

public:
	void InitObjective(const FText& Title);
	/** Starts the watch; an objective without any target completes, so it cannot block the mission. */
	void SetTargets(const TArray<AActor*>& Targets);

	virtual void TickMission(float DeltaTime) override;
	virtual void OnMissionComplete() override;

	FSimpleDelegate OnCompleted;

private:
	bool bM_HasTargets = false;
};
