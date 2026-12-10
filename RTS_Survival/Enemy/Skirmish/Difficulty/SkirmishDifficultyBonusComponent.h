// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "SkirmishDifficultyBonusSettings.h"
#include "TimerManager.h"

#include "SkirmishDifficultyBonusComponent.generated.h"

class ASkirmishEnemyController;

/**
 * @brief Created by ASkirmishEnemyController: once the match difficulty is known it gives that AI the difficulty's
 * bonus from DA_SkirmishDifficultyBonuses (income multipliers, extra starting points, harvesters, training batch,
 * attack tempo read by the scouting component) and keeps promoting the AI's new tanks and squads to the starting
 * veterancy rank. Until then the AI plays without a bonus.
 */
UCLASS(ClassGroup=(Custom))
class RTS_SURVIVAL_API USkirmishDifficultyBonusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USkirmishDifficultyBonusComponent();

	/** @return The applied bonus; the no-bonus defaults until the difficulty is known. */
	const FSkirmishDifficultyBonus& GetBonus() const { return M_Bonus; }
	bool GetIsBonusApplied() const { return bM_IsBonusApplied; }
	ERTSGameDifficulty GetAppliedDifficulty() const { return M_AppliedDifficulty; }

	/**
	 * @brief Scales an attack group and the wait before the next attack by the bonus.
	 * @param InOutMinimum Smallest group; stays at least 1.
	 * @param InOutMaximum Largest group; stays at least the minimum.
	 * @param InOutCooldown Seconds between attacks.
	 */
	static void ScaleAttackTiming(const FSkirmishDifficultyBonus& Bonus, int32& InOutMinimum, int32& InOutMaximum,
	                              double& InOutCooldown);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Unset or missing: the code defaults of USkirmishDifficultyBonusSettings apply.
	UPROPERTY(EditAnywhere, Category = "Skirmish|Difficulty")
	TSoftObjectPtr<USkirmishDifficultyBonusSettings> Settings;

private:
	void TryApplyBonus();
	bool TryGetDifficulty(ERTSGameDifficulty& OutDifficulty) const;
	const USkirmishDifficultyBonusSettings* GetSettings() const;
	void ApplyBonus(ERTSGameDifficulty Difficulty, const FSkirmishDifficultyBonus& Bonus);

	void PromoteNewUnits();
	/** @return Whether the unit was promoted now: it belongs to this AI, was not promoted yet and has veterancy set up. */
	bool TryPromoteUnit(AActor& Unit, int32 Player);
	void PruneDeadPromotedUnits();

	ASkirmishEnemyController* GetController() const;

	FSkirmishDifficultyBonus M_Bonus;
	ERTSGameDifficulty M_AppliedDifficulty = ERTSGameDifficulty::NewToRTS;
	bool bM_IsBonusApplied = false;
	int32 M_DifficultyAttempts = 0;

	// Units already promoted, so a promotion is given once per unit.
	TSet<TWeakObjectPtr<AActor>> M_PromotedUnits;

	FTimerHandle M_ApplyTimer;
	FTimerHandle M_PromoteTimer;
};
