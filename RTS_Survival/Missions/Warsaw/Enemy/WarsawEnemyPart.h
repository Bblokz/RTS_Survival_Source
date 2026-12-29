// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawGroup.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPart.h"

#include "WarsawEnemyPart.generated.h"

class UWarsawBatteryCrew;
struct FWarsawGarrison;

/**
 * @brief The Harvest: garrisons, raids that dig in and block a pocket, the Citadel battery and the late division.
 * Units of this part are never in the pool of the skirmish AI. Everything starts with the first Step, because a
 * checkpoint names the dead garrisons after Match.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawEnemyPart : public UWarsawPart
{
	GENERATED_BODY()

public:
	virtual void Hear(const FWarsawEvent& Event) override;
	virtual void Step(float Seconds) override;
	virtual void ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint) override;

	/** @brief Removes a garrison without a fight (checkpoints, console). @param Point Its layout point, for example g_gate. */
	void KillGarrison(FName Point);

	/** @brief Removes the raids that go to a pocket or stand there (console). @return How many raids. */
	int32 KillRaids(EWarsawPocket Pocket);

	/** @brief Puts a raid at its post on the road of a pocket without the drive (console). */
	void BlockNow(EWarsawPocket Pocket);

	/** @return Units of garrisons, raids and the late division on the map or on their way. */
	int32 CountUnits() const;

	/** @return For the console: per group its units, what each does and how many metres it is from its post. */
	FString Describe() const;

private:
	// ----- Start -----
	void StartEnemy();
	void AddGarrison(const FWarsawGarrison& Row);
	/** @brief Puts back what the state says is on the map: raids on truck roads and the late division. Runs once. */
	void AddWhatStateKnows();

	// ----- Groups -----
	FWarsawGroup& AddGroup(FName Name, EWarsawGroupJob Job);
	void AddRaid(EWarsawRaidTarget Target, int32 Weight, bool bIsThereAlready);
	void AddHeadquartersAttack(FName PathName, const TArray<FEnemyPlacementUnit>& Units);
	void AddLateDivision();
	void MoveGateGarrisonToCourt();
	TArray<FEnemyPlacementUnit> Scale(const TArray<FEnemyPlacementUnit>& Units) const;
	FWarsawGroup* FindGarrison(FName Point);

	/** @brief Keeps the Harvest out of the pictures that the tactical map takes in the first seconds. */
	void StepMapPicture();

	// ----- Spawning -----
	void SpawnSome();
	/** @return How many units it asked for, at most Most. */
	int32 SpawnOfGroup(FWarsawGroup& Group, int32 Most);
	void RequestFighter(FWarsawGroup& Group, int32 Index);
	void OnFighterArrived(int32 GroupId, int32 Index, AActor* Unit);

	// ----- What the rules must know -----
	void TellDeaths();
	void TellDeath(FName Point) const;
	void TellBlocks();
	bool GetIsBlocked(EWarsawPocket Pocket) const;
	void ForgetGoneGroups();

	TArray<FWarsawGroup> M_Groups;
	int32 M_LastGroupId = 0;

	// Garrisons that died before they were made.
	TSet<FName> M_DeadPoints;

	UPROPERTY()
	TObjectPtr<UWarsawBatteryCrew> M_Battery;

	bool bM_HasStarted = false;
	bool bM_IsMapPictureOver = false;
	bool bM_IsLateDivisionSent = false;
};
