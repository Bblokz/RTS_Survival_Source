// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/RTSGameInstance/WorldMissionContext/WorldMissionEnteringDivision.h"
#include "MissionDivisionEntryTypes.generated.h"

class AMissionDivisionEntryPoint;
class UEnemyDivisionArmySpawner;

/** When the division clock of a mission starts counting down to the first arrival. */
UENUM(BlueprintType)
enum class EMissionDivisionClockStart : uint8
{
	// As soon as the mission runs (the paused "start game" screen does not count: world timers wait for it).
	OnMissionStart UMETA(DisplayName = "On Mission Start"),
	// Only when the mission Blueprint calls Start Division Entry Clock on the mission manager (e.g. on an alarm).
	FromBlueprint UMETA(DisplayName = "From Blueprint")
};

/**
 * @brief Mission manager settings for the enemy world divisions that enter this map. Which divisions come is decided
 * on the world map (every enemy division whose influence area covers the operation); this only sets the timing.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FMissionDivisionEntrySettings
{
	GENERATED_BODY()

	// Off: no division ever enters this map, whatever the world map sends.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Division Entry")
	bool bEnableDivisionEntries = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Division Entry",
		meta = (EditCondition = "bEnableDivisionEntries"))
	EMissionDivisionClockStart ClockStart = EMissionDivisionClockStart::OnMissionStart;

	// Seconds from the clock start until the first division enters.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Division Entry",
		meta = (EditCondition = "bEnableDivisionEntries", ClampMin = "0.0", Units = "s"))
	float FirstDivisionDelaySeconds = 600.f;

	// Seconds between two divisions when several enter this map; they never come all at once.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Division Entry",
		meta = (EditCondition = "bEnableDivisionEntries", ClampMin = "0.0", Units = "s"))
	float SecondsBetweenDivisions = 240.f;

	// Editor builds only, and only when the map was NOT launched from the world map (PIE, a direct level load):
	// these divisions enter instead, so the entries can be tested without a campaign. Ignored in packaged games.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Division Entry|Testing",
		meta = (EditCondition = "bEnableDivisionEntries"))
	TArray<FWorldMissionEnteringDivision> EditorTestDivisions;
};

/** Where one scheduled division stands. */
UENUM(BlueprintType)
enum class EMissionDivisionArrivalStatus : uint8
{
	// Counting down to its entry time.
	Waiting,
	// Due: its units are spawning at the entry point.
	Entering,
	// Its units spawned and were sent on from the entry point.
	Arrived,
	// It could not enter (no entry point, no enemy controller, no unit spawned).
	Failed
};

/**
 * @brief One division on the mission's arrival schedule. The director owns the schedule; UI reads it.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FMissionDivisionArrival
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Division Arrival")
	FWorldMissionEnteringDivision Division;

	// Label of the entry point it uses ("Reichstag", "East rail line"); empty when the map has no entry point.
	UPROPERTY(BlueprintReadOnly, Category = "Division Arrival")
	FText EntryLabel;

	// World time (UWorld::GetTimeSeconds, so pauses do not count) at which it enters; only meaningful once the clock
	// runs. Read GetSecondsUntilArrival on the director instead of computing with this.
	UPROPERTY(BlueprintReadOnly, Category = "Division Arrival")
	float ArrivalWorldTimeSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Division Arrival")
	EMissionDivisionArrivalStatus Status = EMissionDivisionArrivalStatus::Waiting;

	// Units that spawned for it (0 until it arrived).
	UPROPERTY(BlueprintReadOnly, Category = "Division Arrival")
	int32 SpawnedUnitCount = 0;

	UPROPERTY()
	TWeakObjectPtr<AMissionDivisionEntryPoint> EntryPoint;

	// Set once it arrived; owned by the entry point and keeps tracking the division's units, so the director can tell
	// at the mission's end whether the division was destroyed (see UMissionDivisionEntryDirector::BuildDivisionOutcomes).
	UPROPERTY()
	TWeakObjectPtr<UEnemyDivisionArmySpawner> ArmySpawner;
};

// The schedule changed: built, clock started, a division started entering, arrived or failed.
DECLARE_MULTICAST_DELEGATE(FOnMissionDivisionArrivalsChanged);
