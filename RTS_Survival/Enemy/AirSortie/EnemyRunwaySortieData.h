// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwayTakeOffCinematic.h"
#include "RTS_Survival/Units/Aircraft/AircraftRunway/AircraftRunwayTakeOff.h"

#include "EnemyRunwaySortieData.generated.h"

class AAircraftMaster;
class USoundBase;

/** Size and pace of the sorties on one difficulty. */
USTRUCT(BlueprintType)
struct FEnemyRunwaySortieLevel
{
	GENERATED_BODY()

	// Aircraft that take off one after another per sortie.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sortie", meta = (ClampMin = "1", ClampMax = "8"))
	int32 AircraftCount = 1;

	// Seconds from the end of a sortie (its last aircraft shot down or gone off the map) to the next take-off.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sortie", meta = (ClampMin = "10.0"))
	float SecondsBetweenSorties = 240.f;

	// Seconds each aircraft stays in the fight once airborne (after its climb-out) before it breaks off to the map
	// edge: the flight to the target, the strafe run and the free hunting after it all fall inside it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sortie", meta = (ClampMin = "10.0"))
	float SortieDurationSeconds = 75.f;
};

/**
 * @brief Balance of an AEnemyRunwaySortieBase (an enemy airstrip whose attack aircraft take off on the runway, strafe
 * the player's units or HQ, hunt, then leave). One asset per airstrip; the placed actor holds the runway points.
 * Berlin: DA_Berlin_SturmovikSorties (Il-2s from the Tiergarten boulevard after the Reichstag alarm).
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UEnemyRunwaySortieData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UEnemyRunwaySortieData();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sorties", DisplayName = "New To RTS")
	FEnemyRunwaySortieLevel NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sorties")
	FEnemyRunwaySortieLevel Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sorties")
	FEnemyRunwaySortieLevel Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sorties", DisplayName = "Brutal (+ Ironman)")
	FEnemyRunwaySortieLevel Brutal;

	// Seconds from the start (the alarm in Berlin) to the first sortie's take-off; the same on every difficulty.
	// The roll and climb-out then take about 20 s on the Berlin boulevard.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0"))
	float FirstSortieDelaySeconds = 120.f;

	// Each pause between sorties is randomised by +/- this fraction (0.1 => 90% - 110%).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float IntervalVarianceFraction = 0.1f;

	// Seconds between the take-offs of one sortie's aircraft (they share the runway).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "1.0"))
	float TakeOffSpacingSeconds = 6.f;

	// Chance a sortie strafes the player HQ; otherwise a random player unit. 0.5 = coin flip.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TargetPlayerHQChance = 0.5f;

	// The enemy strafe ability whose aircraft class and strafe tuning the sorties use (so they hit like that ability).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aircraft")
	EGlobalAbility StrafeTemplateAbility = EGlobalAbility::GA_2xIl2Strafing;

	// Optional: fly this aircraft instead of the template ability's first aircraft class.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aircraft")
	TSoftClassPtr<AAircraftMaster> AircraftClassOverride;

	// Lift-off speed, climb and ground attitude of the aircraft on this runway.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aircraft")
	FAircraftRunwayTakeOffTuning TakeOffTuning;

	// The pilot's radio call at every sortie's take-off; one at random (not the last one twice in a row).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voice")
	TArray<TObjectPtr<USoundBase>> TakeOffPilotLines;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voice")
	ERTSPortraitTypes PilotPortrait = ERTSPortraitTypes::SovietSturmovikPilot;

	// The advisor's answer, queued after the pilot's call; one at random.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voice")
	TArray<TObjectPtr<USoundBase>> AnnouncerResponseLines;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voice")
	ERTSPortraitTypes AnnouncerPortrait = ERTSPortraitTypes::GermanAnnouncer;

	// Skippable shot of the very first take-off (the first aircraft of the first sortie); the first sortie's voice
	// lines wait until it is over, because a cinematic takeover stops the portrait that is playing.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FEnemyRunwayTakeOffCinematicSettings FirstTakeOffCinematic;

	/** @return The sortie size and pace of a difficulty; Ironman uses Brutal. */
	const FEnemyRunwaySortieLevel& GetLevelForDifficulty(const ERTSGameDifficulty Difficulty) const;
};
