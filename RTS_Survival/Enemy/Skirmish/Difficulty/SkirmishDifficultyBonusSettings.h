// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#include "SkirmishDifficultyBonusSettings.generated.h"

/**
 * What a skirmish AI gets on top of its normal play on one difficulty. Multipliers of 1 and counts of 0 leave the AI
 * as it plays without a bonus (New To RTS).
 */
USTRUCT(BlueprintType)
struct FSkirmishDifficultyBonus
{
	GENERATED_BODY()

	// Points per harvested resource: Soviet refinery conversion, Strike Division stock conversion.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0.1"))
	float HarvestIncomeMultiplier = 1.f;

	// Points that come in by themselves over time: training points and both sides' building points.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0.1"))
	float PassiveIncomeMultiplier = 1.f;

	// The AI's starting training and building points; the part above 1 is added once the difficulty is known.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "1.0"))
	float StartingPointsMultiplier = 1.f;

	// 0 = keep. Otherwise each Soviet refinery keeps at least this many harvesters (a higher build focus value stays).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 MinHarvestersPerRefinery = 0;

	// 0 = keep. Otherwise the Soviet AI trains up to this many units per training batch.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Training", meta = (ClampMin = "0"))
	int32 MaxUnitsTrainedPerBatch = 0;

	// Scales the wait between two attacks; below 1 attacks come more often.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks", meta = (ClampMin = "0.1"))
	float AttackCooldownMultiplier = 1.f;

	// Scales the smallest and largest group the AI sends per attack.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks", meta = (ClampMin = "0.1"))
	float AttackSizeMultiplier = 1.f;

	// Veterancy ranks every tank and squad of the AI gets as soon as it exists (0 = none).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units", meta = (ClampMin = "0", ClampMax = "3"))
	int32 StartingVeterancyRanks = 0;

	FString Describe() const;
};

/**
 * @brief Per difficulty bonuses of the skirmish AI (Soviet and Strike Division), read by
 * USkirmishDifficultyBonusComponent on every skirmish AI controller once the match difficulty is known. Without the
 * asset the code defaults of this class apply.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API USkirmishDifficultyBonusSettings : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	USkirmishDifficultyBonusSettings();

	const FSkirmishDifficultyBonus& GetForDifficulty(const ERTSGameDifficulty Difficulty) const;

	// Puts the code defaults back into this asset.
	UFUNCTION(CallInEditor, Category = "Difficulty")
	void ResetToDefaults();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty", DisplayName = "New To RTS")
	FSkirmishDifficultyBonus NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishDifficultyBonus Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishDifficultyBonus Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishDifficultyBonus Brutal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Difficulty")
	FSkirmishDifficultyBonus Ironman;
};
