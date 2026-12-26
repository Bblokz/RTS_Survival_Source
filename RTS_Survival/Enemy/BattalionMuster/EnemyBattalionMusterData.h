// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#include "EnemyBattalionMusterData.generated.h"

/** How the battalion builds up on one difficulty. */
USTRUCT(BlueprintType)
struct FEnemyBattalionMusterLevel
{
	GENERATED_BODY()

	// Seconds between two added units: every period one unit spawns at the spawn points and drives to the muster.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Battalion", meta = (ClampMin = "5.0", Units = "s"))
	float SecondsPerAddedUnit = 90.f;

	// Each added unit picks one of these at random.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Battalion")
	TArray<FEnemyPlacementUnit> UnitOptions;

	// Units the battalion gathers before it attacks; living units at the muster count (losses are replaced).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Battalion", meta = (ClampMin = "1", ClampMax = "40"))
	int32 MaxUnits = 8;
};

/**
 * @brief Balance of an AEnemyBattalionMuster: per difficulty how often a unit is added, which unit types and how many
 * gather before the battalion attacks the player HQ. The placed actor holds the spawn, muster and lead-out points.
 * Berlin: DA_Berlin_HeavyTankBattalion (heavy tanks from the harbour to the boulevard airstrip after the Reichstag
 * alarm; the C++ defaults below are the owner's 2026-12-09 lists).
 */
UCLASS(BlueprintType)
class UEnemyBattalionMusterData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UEnemyBattalionMusterData();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion", DisplayName = "New To RTS")
	FEnemyBattalionMusterLevel NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion")
	FEnemyBattalionMusterLevel Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion")
	FEnemyBattalionMusterLevel Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battalion", DisplayName = "Brutal (+ Ironman)")
	FEnemyBattalionMusterLevel Brutal;

	// Seconds from the start (the alarm in Berlin) to the first added unit; later units follow every period.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0", Units = "s"))
	float FirstUnitDelaySeconds = 20.f;

	// Once the battalion is full it waits for units still driving to the muster, at most this long, then attacks
	// with whoever is there (the late ones join the next battalion).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0", Units = "s"))
	float MaxWaitForArrivalsSeconds = 120.f;

	// The next battalion only gathers once the previous one is destroyed. From then on every period is this much
	// longer (1.25 = 25% slower); it does not grow further with each battalion.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Next Battalion", meta = (ClampMin = "0.1", ClampMax = "10.0"))
	float NextBattalionPeriodMultiplier = 1.25f;

	// A tank stuck in rubble must not keep the next battalion away for good: this long after an attack started the
	// next one gathers anyway.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Next Battalion", meta = (ClampMin = "60.0", Units = "s"))
	float MaxSecondsUntilNextBattalion = 1200.f;

	/** @return The level of a difficulty; Ironman uses Brutal. */
	const FEnemyBattalionMusterLevel& GetLevelForDifficulty(const ERTSGameDifficulty Difficulty) const;
};
