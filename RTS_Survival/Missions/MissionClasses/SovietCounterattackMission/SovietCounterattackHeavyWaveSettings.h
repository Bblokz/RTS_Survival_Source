// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "SovietCounterattackHeavyWaveSettings.generated.h"

class ATankMaster;
class ULevelSequence;
class USoundBase;

/** @brief How many units the heavy wave brings on one difficulty. */
USTRUCT(BlueprintType)
struct FSovietCounterattackHeavyWaveComposition
{
	GENERATED_BODY()

	// HeavyTankClass tanks (KV-1 L-11), on both sides of the priority tank.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy Wave", meta = (ClampMin = "0"))
	int32 HeavyTankCount = 2;

	// PriorityTankClass tanks (IS-1), in the middle of the front row; each gets the priority minimap icon.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy Wave", meta = (ClampMin = "0"))
	int32 PriorityTankCount = 1;

	// EscortSquad squads in a row behind the tanks.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy Wave", meta = (ClampMin = "0"))
	int32 EscortSquadCount = 4;
};

/**
 * @brief Data of the Soviet counterattack's heavy wave (USovietCounterattackSettings::HeavyWave): part way through the
 * Survive countdown an extra group of heavy tanks with an infantry escort comes from behind the centre spawn and
 * attack-moves like the other centre groups. It is shown in a short skippable cinematic, followed by the vehicle info
 * takeovers of both tank types and an announcer line; the priority tank is marked on the minimap until it dies.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API USovietCounterattackHeavyWaveSettings : public UDataAsset
{
	GENERATED_BODY()

public:
	USovietCounterattackHeavyWaveSettings();

	UFUNCTION(BlueprintPure, Category = "Heavy Wave")
	const FSovietCounterattackHeavyWaveComposition& GetComposition(const ERTSGameDifficulty Difficulty) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave")
	bool bEnabled = true;

	// When it comes: this fraction of the Survive countdown (WaveCount x SecondsBetweenWaves of the difficulty).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SurviveTimeFraction = 0.5f;

	// ---- Units ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Units", DisplayName = "New To RTS")
	FSovietCounterattackHeavyWaveComposition NewToRTS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Units")
	FSovietCounterattackHeavyWaveComposition Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Units")
	FSovietCounterattackHeavyWaveComposition Hard;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Units")
	FSovietCounterattackHeavyWaveComposition Brutal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Units")
	FSovietCounterattackHeavyWaveComposition Ironman;

	// Exact class spawned (the regular variant, whatever the enemy director would pick).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Units")
	TSoftClassPtr<ATankMaster> HeavyTankClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Units")
	TSoftClassPtr<ATankMaster> PriorityTankClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Units")
	ESquadSubtype EscortSquad = ESquadSubtype::Squad_Rus_Mosin;

	// ---- Spawn ----
	// On: the front row forms at SpawnLocation (keep it well inside the map edge so the group can turn and path).
	// Off: it forms DistanceBehindCentreSpawn behind the counterattack's centre spawn.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Spawn")
	bool bUseOwnSpawnLocation = false;

	// Centre of the front row (z 0 = traced to the ground); the escorts form EscortRowDistance behind it, away from
	// the first route point.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Spawn",
		meta = (EditCondition = "bUseOwnSpawnLocation"))
	FVector SpawnLocation = FVector::ZeroVector;

	// The group forms this far behind the centre spawn (away from its route), so it never overlaps a regular centre
	// group that spawns at the same moment.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Spawn",
		meta = (ClampMin = "0.0", EditCondition = "not bUseOwnSpawnLocation"))
	float DistanceBehindCentreSpawn = 1600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Spawn", meta = (ClampMin = "100.0"))
	float TankSpacing = 900.f;

	// The escort row stands this far behind the tanks.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Spawn", meta = (ClampMin = "100.0"))
	float EscortRowDistance = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Spawn", meta = (ClampMin = "100.0"))
	float EscortSpacing = 700.f;

	// ---- Cinematic ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic")
	bool bShowCinematic = true;

	// Empty level sequence that only clocks the takeover (its length is set at runtime).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic")
	TSoftObjectPtr<ULevelSequence> Sequence;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic", meta = (ClampMin = "0.5"))
	float CinematicSeconds = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic")
	bool bAllowSkipping = true;

	// The camera stands ahead of the group (towards where it attacks, inside the map), beside and above it, and keeps
	// the priority tank in view.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic")
	float CameraAhead = 2400.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic")
	float CameraSide = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic")
	float CameraHeight = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic", meta = (ClampMin = "10.0"))
	float FieldOfView = 55.f;

	// The camera drifts this far towards the group over the shot.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic", meta = (ClampMin = "0.0"))
	float CameraPushIn = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic", meta = (ClampMin = "0.0"))
	float RevealRadius = 4000.f;

	// The shot waits this long at most for another cinematic (the first wave's arrival) to end; then it is skipped.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Cinematic", meta = (ClampMin = "0.0"))
	float MaxWaitForOtherCinematicSeconds = 30.f;

	// ---- Intel and announcer ----
	// Rows of the vehicle info takeover library (DT_VehicleInfoTakeovers), shown one after the other after the shot.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Intel")
	FName HeavyTankInfoEntry = TEXT("KV1_L11");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Intel")
	FName PriorityTankInfoEntry = TEXT("IS1");

	// Plays once both info takeovers are closed (a takeover pauses the game, which would freeze the line mid-word);
	// at once when the player turned unit intel off.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Intel")
	TObjectPtr<USoundBase> VoiceLine = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Intel")
	ERTSPortraitTypes VoiceLinePortrait = ERTSPortraitTypes::GermanAnnouncer;

	// The priority tank's own marker, attached to it until it dies (instead of the kill-remaining AttackTarget icon).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy Wave|Intel")
	EMinimapIconType PriorityTankIcon = EMinimapIconType::EnemyBoss;
};
