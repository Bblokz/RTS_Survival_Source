// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishDifficultyBonusSettings.h"

namespace SkirmishDifficultyBonusDefaults
{
	struct FBonusSpec
	{
		float Income;
		float StartingPoints;
		int32 MinHarvesters;
		int32 MaxBatch;
		float AttackCooldown;
		float AttackSize;
		int32 VeterancyRanks;
	};

	FSkirmishDifficultyBonus MakeBonus(const FBonusSpec& Spec)
	{
		FSkirmishDifficultyBonus Bonus;
		Bonus.HarvestIncomeMultiplier = Spec.Income;
		Bonus.PassiveIncomeMultiplier = Spec.Income;
		Bonus.StartingPointsMultiplier = Spec.StartingPoints;
		Bonus.MinHarvestersPerRefinery = Spec.MinHarvesters;
		Bonus.MaxUnitsTrainedPerBatch = Spec.MaxBatch;
		Bonus.AttackCooldownMultiplier = Spec.AttackCooldown;
		Bonus.AttackSizeMultiplier = Spec.AttackSize;
		Bonus.StartingVeterancyRanks = Spec.VeterancyRanks;
		return Bonus;
	}
}

FString FSkirmishDifficultyBonus::Describe() const
{
	return FString::Printf(
		TEXT("harvest=x%.2f passive=x%.2f start=x%.2f harvesters>=%d batch=%d cooldown=x%.2f size=x%.2f vet=%d"),
		HarvestIncomeMultiplier, PassiveIncomeMultiplier, StartingPointsMultiplier, MinHarvestersPerRefinery,
		MaxUnitsTrainedPerBatch, AttackCooldownMultiplier, AttackSizeMultiplier, StartingVeterancyRanks);
}

USkirmishDifficultyBonusSettings::USkirmishDifficultyBonusSettings()
{
	ResetToDefaults();
}

void USkirmishDifficultyBonusSettings::ResetToDefaults()
{
	using namespace SkirmishDifficultyBonusDefaults;
	// New To RTS is the AI without a bonus; the batch of 3 and 2 harvesters per refinery are the AI's own values.
	NewToRTS = FSkirmishDifficultyBonus();
	Normal = MakeBonus({1.1f, 1.f, 2, 3, 0.9f, 1.f, 0});
	Hard = MakeBonus({1.25f, 1.5f, 3, 4, 0.8f, 1.15f, 0});
	Brutal = MakeBonus({1.5f, 2.f, 3, 4, 0.7f, 1.3f, 0});
	Ironman = MakeBonus({1.75f, 2.5f, 4, 5, 0.6f, 1.4f, 1});
}

const FSkirmishDifficultyBonus& USkirmishDifficultyBonusSettings::GetForDifficulty(
	const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS;
	case ERTSGameDifficulty::Hard:
		return Hard;
	case ERTSGameDifficulty::Brutal:
		return Brutal;
	case ERTSGameDifficulty::Ironman:
		return Ironman;
	default:
		return Normal;
	}
}
