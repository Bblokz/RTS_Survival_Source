// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
// Before the mission manager: its headers use engine types without including them.
#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Coop/Missions/Stages/CoopMissionStage.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"

#include "CoopParisMissionManager.generated.h"

class UCoopParisData;
struct FCoopParisSnapshot;

/** @brief One stage of Coop_Paris. The host decides its state; the Blueprint only holds its texts and reactions. */
UCLASS(Blueprintable, EditInlineNew, DefaultToInstanced)
class UCoopParisStage : public UCoopMissionStage
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;

	/** Runs on both PCs when the stage starts. A guest who comes back gets it once for every stage that runs. */
	UFUNCTION(BlueprintImplementableEvent, Category="Coop")
	void BP_OnParisStageActivated();

	/** Runs on both PCs when the stage ends. bWasCompleted is false when it failed. */
	UFUNCTION(BlueprintImplementableEvent, Category="Coop")
	void BP_OnParisStageEnded(bool bWasCompleted);
};

/**
 * @brief Place once in Coop_Paris. Missions lists the stages in the order of the match, as on a single-player map.
 * The director of the match (UCoopParisDirector) runs them.
 */
UCLASS(Blueprintable)
class ACoopParisMissionManager : public AActor
{
	GENERATED_BODY()

public:
	ACoopParisMissionManager();

	/** @return The manager of the map; makes one from the Blueprint when the map has none, and null without that. */
	static ACoopParisMissionManager* FindOrCreate(UWorld& World);

	/** @return False with an error in the log when a stage is missing or listed twice. */
	bool GetHasAllStages() const;
	const UCoopParisStage* FindStage(ECoopParisStage Stage) const;

	/** Raises the stage events for everything that changed; both PCs call it with what the host has decided. */
	void ShowStates(const FCoopParisSnapshot& Snapshot);

private:
	UPROPERTY(EditAnywhere, Instanced, Category="Coop")
	TArray<TObjectPtr<UCoopParisStage>> Missions;

	ECoopParisStageState M_ShownStates[CoopParis::StageCount] = {};
};
