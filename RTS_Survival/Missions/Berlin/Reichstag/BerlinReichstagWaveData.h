// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawnerTypes.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#include "BerlinReichstagWaveData.generated.h"

/** The units of one Reichstag attack wave on one difficulty: a full list, not added on top of easier levels. */
USTRUCT(BlueprintType)
struct FBerlinReichstagWaveLevel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Units")
	TArray<FEnemyWaveSpawnerUnitEntry> WaveUnits;
};

/**
 * @brief The attack waves the Reichstag base sends at the player's HQ once the alarm is raised, for as long as its
 * factory stands (BerlinMissionScripting.md section 17). Mission_Berlin_ResponseForce (the alarm stage) calls
 * StartReichstagAttackWaves with this asset; before the alarm no wave leaves (owner 2026-11-30). The waves run on the
 * placed wave spawner SpawnerId (its points, minimap marker and owning building), this asset sets the units and pace.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UBerlinReichstagWaveData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UBerlinReichstagWaveData();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units", DisplayName = "New To RTS")
	FBerlinReichstagWaveLevel NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	FBerlinReichstagWaveLevel Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	FBerlinReichstagWaveLevel Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units", DisplayName = "Brutal (+ Ironman)")
	FBerlinReichstagWaveLevel Brutal;

	// Seconds from StartReichstagAttackWaves (the alarm) to the first wave.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0"))
	float FirstWaveDelaySeconds = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "10.0"))
	float WaveIntervalSeconds = 120.f;

	// Each interval is randomised by +/- this fraction (0.1 => 108 - 132 s at 120 s).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float IntervalVarianceFraction = 0.1f;

	// The placed AEnemyWaveSpawner at the Reichstag that runs the waves.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawner")
	FName SpawnerId = FName(TEXT("RT_AttackWaves"));

	/**
	 * @brief Feeds the difficulty's units and the pace into the Reichstag wave spawner and starts it; the waves stop
	 * for good once the spawner's owning building (the Reichstag factory) is destroyed.
	 * @param WorldContextObject Any object in the mission world.
	 * @param WaveData This asset (DA_Berlin_ReichstagWaves).
	 * @param Difficulty The running difficulty; Ironman uses Brutal.
	 * @return False when the asset, the spawner or the units are missing.
	 */
	UFUNCTION(BlueprintCallable, Category = "Berlin|Reichstag", meta = (WorldContext = "WorldContextObject"))
	static bool StartReichstagAttackWaves(const UObject* WorldContextObject, UBerlinReichstagWaveData* WaveData,
	                                      const ERTSGameDifficulty Difficulty);

	/** @return The wave units of a difficulty; Ironman uses Brutal. */
	const TArray<FEnemyWaveSpawnerUnitEntry>& GetWaveUnitsForDifficulty(const ERTSGameDifficulty Difficulty) const;
};
