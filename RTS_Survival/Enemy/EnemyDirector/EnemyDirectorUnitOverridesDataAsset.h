// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/TrainingOptionClassSetup.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "EnemyDirectorUnitOverridesDataAsset.generated.h"

enum class EEnemyDirector : uint8;
struct FTrainingOption;

/**
 * @brief What a director version costs instead of its subtype's price. Data only so far: nothing charges it yet (the
 * Council system that buys director versions is not built).
 */
USTRUCT(BlueprintType)
struct FDirectorTankCost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Overrides|Tank")
	ETankSubtype TankSubtype = ETankSubtype::Tank_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Overrides|Tank")
	TMap<ERTSResourceType, int32> ResourceCosts;
};

/** Sparse class replacements configured for one enemy director. */
USTRUCT(BlueprintType)
struct FEnemyDirectorUnitOverrides
{
	GENERATED_BODY()

	/**
	 * @brief Flattens the four typed lists into spawner keys, so the mission swap and the per-player skirmish lookup
	 * read the same rows. Rows without a subtype or class are reported and skipped.
	 * @param OutUnitClasses Receives one entry per valid row; a later row for the same key wins.
	 */
	void CollectUnitClasses(TMap<FTrainingOption, TSoftClassPtr<AActor>>& OutUnitClasses) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Unit Overrides|Tank")
	TArray<FTankTrainingOptionSetup> M_TankOverrides;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Unit Overrides|Tank")
	TArray<FDirectorTankCost> M_TankCosts;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Unit Overrides|Squad")
	TArray<FSquadTrainingOptionSetup> M_SquadOverrides;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Unit Overrides|Nomadic")
	TArray<FNomadicTrainingOptionSetup> M_NomadicOverrides;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Unit Overrides|Aircraft")
	TArray<FAircraftTrainingOptionSetup> M_AircraftOverrides;
};

/**
 * @brief Designers use this asset to configure the sparse unit-class differences for Forge and Harvest missions.
 */
UCLASS(BlueprintType)
class UEnemyDirectorUnitOverridesDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	const FEnemyDirectorUnitOverrides* FindOverrides(const EEnemyDirector EnemyDirector) const;

private:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Director of Forge", meta = (AllowPrivateAccess = "true"))
	FEnemyDirectorUnitOverrides M_DirectorOfForgeOverrides;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Director of Harvest", meta = (AllowPrivateAccess = "true"))
	FEnemyDirectorUnitOverrides M_DirectorOfHarvestOverrides;
};
