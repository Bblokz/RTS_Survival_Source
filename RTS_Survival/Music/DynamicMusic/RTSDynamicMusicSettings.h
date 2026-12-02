// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTSDynamicMusicTypes.h"
#include "RTSDynamicMusicSettings.generated.h"

/**
 * @brief Project settings (Game > Dynamic Battle Music): how much fighting counts as combat and as intense combat,
 * how fast the music follows, and the default music per state. URTSDynamicMusicSubsystem reads them; a map only
 * runs the system when its mission manager has Use Dynamic Battle Music on.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dynamic Battle Music"))
class RTS_SURVIVAL_API URTSDynamicMusicSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	URTSDynamicMusicSettings();

	/**
	 * Only the player's units add to the battle score (when they fire or get hit). Off: enemy and allied units
	 * count too, so fights the player has no part in also change the music.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Detection")
	bool bOnlyCountPlayerUnits = true;

	/**
	 * Score added when one soldier or squad starts fighting. A unit that keeps fighting adds its score again about
	 * every 5 seconds. Every soldier of a squad counts, plus the squad itself, so keep this low.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Detection|Score Per Unit", meta = (ClampMin = "0.0"))
	float InfantryScore = 0.15f;

	/** Tanks, other vehicles and aircraft. */
	UPROPERTY(Config, EditAnywhere, Category = "Detection|Score Per Unit", meta = (ClampMin = "0.0"))
	float VehicleScore = 1.f;

	/** Building expansions, standalone turrets and garrisoned buildings. */
	UPROPERTY(Config, EditAnywhere, Category = "Detection|Score Per Unit", meta = (ClampMin = "0.0"))
	float EmplacementScore = 0.75f;

	/**
	 * Time in which the battle score halves without new fighting. Longer: the music calms down later and a steady
	 * fight reaches a higher score (about 0.3 x this value x the summed score of the units that keep fighting).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Detection", meta = (ClampMin = "0.5", Units = "s"))
	float ScoreHalfLifeSeconds = 8.f;

	/** Cap on the battle score, so a huge battle does not keep the combat music for minutes after it ends. */
	UPROPERTY(Config, EditAnywhere, Category = "Detection", meta = (ClampMin = "1.0"))
	float MaxBattleScore = 40.f;

	/** Battle score at which the combat music starts. */
	UPROPERTY(Config, EditAnywhere, Category = "States", meta = (ClampMin = "0.1"))
	float CombatEnterScore = 3.f;

	/** Combat music ends when the score drops below this. Keep it well below the enter score. */
	UPROPERTY(Config, EditAnywhere, Category = "States", meta = (ClampMin = "0.05"))
	float CombatExitScore = 1.f;

	/** Battle score at which the intense combat music starts. */
	UPROPERTY(Config, EditAnywhere, Category = "States", meta = (ClampMin = "0.1"))
	float IntenseCombatEnterScore = 15.f;

	/** Intense combat music ends when the score drops below this. Keep it well below the enter score. */
	UPROPERTY(Config, EditAnywhere, Category = "States", meta = (ClampMin = "0.05"))
	float IntenseCombatExitScore = 7.f;

	/** A combat state lasts at least this long before the music calms down; escalating never waits. */
	UPROPERTY(Config, EditAnywhere, Category = "States", meta = (ClampMin = "0.0", Units = "s"))
	float MinSecondsInCombatState = 20.f;

	/** Time without combat before the long no combat music fades in; 0 never plays it. */
	UPROPERTY(Config, EditAnywhere, Category = "States", meta = (ClampMin = "0.0", Units = "s"))
	float LongNoCombatAfterSeconds = 180.f;

	/** Fade-out of the playing track when the fighting grows. */
	UPROPERTY(Config, EditAnywhere, Category = "Fades", meta = (ClampMin = "0.0", Units = "s"))
	float EscalateFadeOutSeconds = 1.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Fades", meta = (ClampMin = "0.0", Units = "s"))
	float EscalateFadeInSeconds = 0.5f;

	/** Fade-out of the playing track when the fighting dies down, and when a mission hands the music back. */
	UPROPERTY(Config, EditAnywhere, Category = "Fades", meta = (ClampMin = "0.0", Units = "s"))
	float CalmFadeOutSeconds = 4.f;

	UPROPERTY(Config, EditAnywhere, Category = "Fades", meta = (ClampMin = "0.0", Units = "s"))
	float CalmFadeInSeconds = 3.f;

	/**
	 * Time after the map starts before the system takes over the music. Music requested before that moment (the
	 * opening music) is replaced; music a mission requests after it overrides the system.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Start", meta = (ClampMin = "0.1", Units = "s"))
	float StartDelaySeconds = 2.f;

	/** Music per state for maps whose mission manager leaves every state empty (one empty state is silence). */
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	FRTSDynamicMusicProfile DefaultProfile;

	/** Writes every state change with the battle score, and whether its music played or was refused, to the log. */
	UPROPERTY(Config, EditAnywhere, Category = "Debug")
	bool bLogStateChanges = false;
};
