// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "WorldMissionEnemyArmy.h"
#include "WorldMissionEnteringDivision.generated.h"

/**
 * @brief One enemy world division that enters a mission map while it is fought. The world map lists every enemy division
 * whose influence area covers the operation (the same rule as the strength report); the mission's division entry
 * director brings them in one by one at the map's placed entry points.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWorldMissionEnteringDivision
{
	GENERATED_BODY()

	// The world division this came from; invalid for test divisions set on a mission manager.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entering Division")
	FGuid DivisionKey;

	// Name shown on the division timer; empty uses the division type's name.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entering Division")
	FText DisplayName;

	// The division's units as it has them now (losses removed). Convoys only count trucks.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entering Division")
	FWorldMissionEnemyArmy Army;

	FText GetDisplayNameOrTypeName() const
	{
		if (not DisplayName.IsEmpty())
		{
			return DisplayName;
		}

		return UEnum::GetDisplayValueAsText(Army.DivisionType);
	}
};

/** What became of an entering division by the time the mission reported its result. */
UENUM(BlueprintType)
enum class EWorldMissionDivisionFate : uint8
{
	// Its entry time never came, or no unit of it could spawn: the world division is untouched.
	NotEntered,
	// It entered and at least one of its units still fights for the enemy.
	Survived,
	// It entered and every unit that spawned for it is dead (or was captured): the world map removes the division.
	Destroyed
};

/**
 * @brief How one entering division fared on the mission map. The mission's division entry director writes one per
 * scheduled division into FWorldMissionResult when the mission reports its result; the world map applies them.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWorldMissionDivisionOutcome
{
	GENERATED_BODY()

	// FWorldMissionEnteringDivision::DivisionKey; invalid for test divisions.
	UPROPERTY(BlueprintReadOnly, Category = "Division Outcome")
	FGuid DivisionKey;

	UPROPERTY(BlueprintReadOnly, Category = "Division Outcome")
	EWorldMissionDivisionFate Fate = EWorldMissionDivisionFate::NotEntered;

	UPROPERTY(BlueprintReadOnly, Category = "Division Outcome")
	int32 SpawnedUnitCount = 0;

	// Units of it still alive and hostile to the player when the result was reported.
	UPROPERTY(BlueprintReadOnly, Category = "Division Outcome")
	int32 SurvivingUnitCount = 0;

	// One entry per vehicle it lost (killed or captured); a surviving division loses these on the world map too.
	UPROPERTY(BlueprintReadOnly, Category = "Division Outcome")
	TArray<ETankSubtype> LostVehicles;

	// One entry per squad it lost (every soldier dead or the squad captured).
	UPROPERTY(BlueprintReadOnly, Category = "Division Outcome")
	TArray<ESquadSubtype> LostSquads;

	int32 GetLostUnitCount() const { return LostVehicles.Num() + LostSquads.Num(); }
};
