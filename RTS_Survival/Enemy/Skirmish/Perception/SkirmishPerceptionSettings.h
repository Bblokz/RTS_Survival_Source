// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "SkirmishPerceptionSettings.generated.h"

/**
 * How a skirmish AI turns what it saw of the hostile players into needs, and what a need changes. Evidence is a score
 * per hostile player that halves every half-life; a need reaches a level for every threshold its score has passed.
 */
USTRUCT(BlueprintType)
struct FSkirmishPerceptionTuning
{
	GENERATED_BODY()

	// Seconds between two looks at the world (aircraft overhead, hostile units in vision).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Observation", meta = (ClampMin = "0.5"))
	float ThinkIntervalSeconds = 2.f;

	// An air attack or barrage counts when it comes this close (cm) to a structure of the AI.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Observation", meta = (ClampMin = "0.0"))
	float StructureRadius = 6000.f;

	// ... or this close (cm) to one of its tanks or squads; that counts for UnitEvidenceShare of the evidence.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Observation", meta = (ClampMin = "0.0"))
	float UnitRadius = 3500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Observation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float UnitEvidenceShare = 0.5f;

	// Air attack evidence halves after this many seconds without new attacks.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air attacks", meta = (ClampMin = "1.0"))
	float AirAttackHalfLifeSeconds = 180.f;

	// Evidence of one air strike ability (strafing run, carpet bombing, incendiary strike, air minefield) aimed at the AI.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air attacks", meta = (ClampMin = "0.0"))
	float AirStrikeAbilityEvidence = 1.f;

	// Evidence of one hostile aircraft seen on an attack order over the AI, counted again every AircraftRecountSeconds
	// it keeps attacking there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air attacks", meta = (ClampMin = "0.0"))
	float AircraftSightingEvidence = 0.5f;

	// An aircraft in its attack dive counts this many times the sighting evidence.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air attacks", meta = (ClampMin = "1.0"))
	float AttackDiveMultiplier = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air attacks", meta = (ClampMin = "1.0"))
	float AircraftRecountSeconds = 20.f;

	// The aircraft of an air strike ability are that same strike: aircraft seen this close (cm) to where a strike
	// was aimed, within this many seconds of it, add no evidence of their own.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air attacks", meta = (ClampMin = "0.0"))
	float StrikeMergeRadius = 9000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air attacks", meta = (ClampMin = "0.0"))
	float StrikeMergeSeconds = 40.f;

	// One anti-air position is wanted for every threshold the air attack score has passed (ascending).
	// Defaults: 2 strikes in a few minutes = 1 position, sustained strikes = 2, heavy spam = 3.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air attacks")
	TArray<float> AntiAirThresholds = {2.f, 4.5f, 8.f};

	// What the AI saw of the hostile army (tanks, squads, artillery) halves after this many seconds out of sight.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Army", meta = (ClampMin = "1.0"))
	float ArmySeenHalfLifeSeconds = 120.f;

	// Armour points of one hostile tank in the AI's vision, by weight class.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Army", meta = (ClampMin = "0.0"))
	float LightTankPoints = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Army", meta = (ClampMin = "0.0"))
	float MediumTankPoints = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Army", meta = (ClampMin = "0.0"))
	float HeavyTankPoints = 2.f;

	// Anti-tank need level per threshold of armour points seen at once (ascending).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Army")
	TArray<float> AntiTankThresholds = {4.f, 8.f, 14.f};

	// Anti-infantry need level per threshold of hostile infantry squads seen at once (ascending).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Army")
	TArray<float> AntiInfantryThresholds = {4.f, 8.f, 12.f};

	// Evidence of one barrage ability aimed at the AI; artillery pieces in vision count one each.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Army", meta = (ClampMin = "0.0"))
	float BarrageAbilityEvidence = 1.f;

	// Artillery need level per threshold (ascending). Recorded and logged; nothing reacts to it yet.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Army")
	TArray<float> ArtilleryThresholds = {2.f, 5.f};

	// Seconds between two reviews of the training reaction.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Training", meta = (ClampMin = "1.0"))
	float TrainingReviewSeconds = 15.f;

	// At each review the anti-tank / anti-infantry training pressure is topped up to this much per need level.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Training", meta = (ClampMin = "0.0"))
	float TrainingPressurePerLevel = 1.5f;

	// Seconds between two status lines in the log while anything is perceived.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Debug", meta = (ClampMin = "1.0"))
	float StatusLogSeconds = 30.f;

	FString Describe() const;
};

/**
 * @brief Tuning of the skirmish AI's perception (USkirmishPerceptionComponent on every skirmish AI controller).
 * Without the asset (DA_SkirmishPerception) the code defaults of FSkirmishPerceptionTuning apply.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API USkirmishPerceptionSettings : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Puts the code defaults back into this asset.
	UFUNCTION(CallInEditor, Category = "Perception")
	void ResetToDefaults();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Perception")
	FSkirmishPerceptionTuning Tuning;
};
