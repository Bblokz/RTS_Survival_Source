// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"

#include "EnemyAirPatrolData.generated.h"

/** The units one air-landed patrol brings on one difficulty: a full list, not added on top of easier levels. */
USTRUCT(BlueprintType)
struct FEnemyAirPatrolLevel
{
	GENERATED_BODY()

	// Spread over the landing pads in turn (unit 1 on pad 1, unit 2 on pad 2...); one cargo plane drop per used pad.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Units")
	TArray<FEnemyAirDropUnitEntry> PatrolUnits;
};

/**
 * @brief Force and pace of an AEnemyAirPatrolBase (an enemy airfield that flies in a patrol every few minutes). One
 * asset per airfield; the placed actor holds the pads and the patrol points.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UEnemyAirPatrolData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UEnemyAirPatrolData();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units", DisplayName = "New To RTS")
	FEnemyAirPatrolLevel NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	FEnemyAirPatrolLevel Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units")
	FEnemyAirPatrolLevel Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Units", DisplayName = "Brutal (+ Ironman)")
	FEnemyAirPatrolLevel Brutal;

	// Seconds from the start (BeginPlay or StartAirPatrols) to the first patrol's planes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0"))
	float FirstPatrolDelaySeconds = 60.f;

	// Seconds between patrol flights. A flight is skipped while any unit of the previous patrol lives.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "10.0"))
	float PatrolIntervalSeconds = 240.f;

	// Each interval is randomised by +/- this fraction (0.1 => 90% - 110%).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float IntervalVarianceFraction = 0.1f;

	// The aircraft drop ability the planes copy (aircraft, landing and unloading are the ability's own).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery")
	EGlobalAbility CargoPlaneAbility = EGlobalAbility::GA_SovietT34Drop;

	// The announcer warns the player of each flight, as for the enemy AI's own drops.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery")
	bool bWarnPlayer = false;

	// The planes come in from the map edge on a fixed bearing from each pad and leave the same way, instead of from a
	// random point on the enemy's aircraft edge (which lies beyond the enemy controller and can be behind the player's
	// base). Use it to keep the flights off the player's base.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery")
	bool bUseFixedApproach = false;

	// World yaw (degrees) of the direction the planes come from, seen from the pads: 0 = from +X, 90 = from +Y,
	// 180 = from -X, -90 = from -Y. The placed base draws the approach lines when selected.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Delivery",
		meta = (EditCondition = "bUseFixedApproach", ClampMin = "-180.0", ClampMax = "180.0"))
	float ApproachFromYaw = 180.f;

	// How the patrol guards each point and helps its units in combat.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Patrol")
	FRandomPatrolWithAttackMoveSettings PatrolSettings;

	// How a patrol (or a flight after the alarm) helps its units on the way to the player's base.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Patrol")
	FAttackMoveWaveSettings AttackSettings;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Patrol", meta = (ClampMin = "1"))
	int32 MaxFormationWidth = 3;

	// Once the last vehicle of a patrol is destroyed its infantry runs to the enemy fallback rally point (in Berlin:
	// the Reichstag alarm). Needs a running fallback watch.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Patrol")
	bool bInfantryFleesWhenVehiclesLost = true;

	/** @return The patrol units of a difficulty; Ironman uses Brutal. */
	const TArray<FEnemyAirDropUnitEntry>& GetPatrolUnitsForDifficulty(const ERTSGameDifficulty Difficulty) const;
};
