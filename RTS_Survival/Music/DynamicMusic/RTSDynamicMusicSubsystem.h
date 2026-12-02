// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSDynamicMusicTypes.h"
#include "RTSDynamicMusicSubsystem.generated.h"

class URTSComponent;
class URTSDynamicMusicSettings;
class URTSMusicManager;

/**
 * @brief Picks the music from how much fighting goes on: URTSComponent reports each unit that starts fighting, the
 * reports add up to a battle score that fades over time, and the score decides between no combat, combat and
 * intense combat music. Off until the map's mission manager starts it; music a mission requests always wins.
 */
UCLASS()
class RTS_SURVIVAL_API URTSDynamicMusicSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	static URTSDynamicMusicSubsystem* Get(const UObject* WorldContextObject);

	/** @brief Switches the system on for this map; it takes over the music after the start delay. */
	void StartDynamicMusic(const FRTSDynamicMusicProfile& MissionProfile);

	/** @brief Switches the system off for the rest of the map (mission end); the playing music is left alone. */
	void StopDynamicMusic();

	/** @brief New music per state; used from the next state change, the playing track is not cut. */
	void SetMissionProfile(const FRTSDynamicMusicProfile& MissionProfile);

	/** Called by URTSComponent each time a unit goes from not fighting to fighting; one bool check while off. */
	FORCEINLINE void ReportUnitEnteredCombat(const URTSComponent& UnitRTSComponent)
	{
		if (not bM_IsEnabled)
		{
			return;
		}
		HandleUnitEnteredCombat(UnitRTSComponent);
	}

	bool GetIsEnabled() const { return bM_IsEnabled; }
	ERTSDynamicMusicState GetCurrentState() const { return M_State; }
	// The score as of the last report or evaluation; it is only brought up to date when one of those happens.
	float GetBattleScore() const { return M_BattleScore; }

private:
	bool bM_IsEnabled = false;

	// Set once the music manager could play and this system took the music over; before that only the score runs.
	bool bM_HasTakenOverMusic = false;

	ERTSDynamicMusicState M_State = ERTSDynamicMusicState::NoCombat;

	// Game time, so a paused game neither adds reports nor lets the score fade.
	double M_StateEnterSeconds = 0.0;

	float M_BattleScore = 0.f;

	// Game time the score was last brought up to date; the fade is computed from it only when the score is read.
	double M_LastScoreSeconds = 0.0;

	int32 M_TakeOverAttempts = 0;

	FRTSDynamicMusicProfile M_MissionProfile;

	// Mission profile (or the project defaults when it is empty) with categories without tracks removed.
	FRTSDynamicMusicProfile M_ResolvedProfile;

	FTimerHandle M_TakeOverTimerHandle;

	// The one timer of the running system: fires when the score will have dropped below the current state's exit
	// score, or when the long no combat music is due. Nothing ticks or polls.
	FTimerHandle M_EvaluationTimerHandle;

	FDelegateHandle M_ScriptedMusicReleasedHandle;

	FDelegateHandle M_DynamicMusicPlayedOnceHandle;

	void HandleUnitEnteredCombat(const URTSComponent& UnitRTSComponent);
	float GetScoreForUnit(const URTSComponent& UnitRTSComponent, const URTSDynamicMusicSettings& Settings) const;

	void TryTakeOverMusic();
	void ScheduleTakeOver(const float DelaySeconds);

	void BringScoreUpToDate(const double NowSeconds, const URTSDynamicMusicSettings& Settings);
	void EvaluateState(const double NowSeconds, const URTSDynamicMusicSettings& Settings);
	void OnEvaluationTimer();

	ERTSDynamicMusicState DetermineState(const double NowSeconds, const URTSDynamicMusicSettings& Settings) const;
	ERTSDynamicMusicState DetermineStateFromIntenseCombat(const bool bMayCalmDown,
	                                                      const URTSDynamicMusicSettings& Settings) const;
	ERTSDynamicMusicState DetermineStateFromCombat(const bool bMayCalmDown,
	                                               const URTSDynamicMusicSettings& Settings) const;
	ERTSDynamicMusicState DetermineStateFromNoCombat(const double NowSeconds,
	                                                 const URTSDynamicMusicSettings& Settings) const;

	void EnterState(const ERTSDynamicMusicState NewState, const double NowSeconds,
	                const URTSDynamicMusicSettings& Settings);

	/**
	 * @brief Sets the evaluation timer to the moment the current state can end without new reports.
	 * @param NowSeconds Game time the score is up to date for.
	 * @param Settings Thresholds and times.
	 */
	void ScheduleNextEvaluation(const double NowSeconds, const URTSDynamicMusicSettings& Settings);
	// @return Negative when the current state never ends by itself.
	float GetSecondsUntilStateCanEnd(const double NowSeconds, const URTSDynamicMusicSettings& Settings) const;
	float GetSecondsUntilScoreDropsTo(const float TargetScore, const URTSDynamicMusicSettings& Settings) const;
	bool GetHasLongNoCombatMusic(const URTSDynamicMusicSettings& Settings) const;

	void PlayMusicForCurrentState(const bool bEscalating);
	ERTSMusicType PickMusicTypeForCurrentState(const URTSMusicManager& MusicManager) const;
	void OnScriptedMusicReleased();
	// The long no combat track ended: back to the no combat state, whose wait for the next one starts again.
	void OnDynamicMusicPlayedOnce();

	void ResolveProfile(const URTSMusicManager& MusicManager);
	TArray<ERTSMusicType> ResolveMusicTypesForState(const ERTSDynamicMusicState State,
	                                                const URTSMusicManager& MusicManager) const;

	// Null without an RTS game instance (other game modes, tools); not an error.
	URTSMusicManager* GetMusicManager() const;
	void DetachFromMusicManager();
	double GetGameTimeSeconds() const;
};
