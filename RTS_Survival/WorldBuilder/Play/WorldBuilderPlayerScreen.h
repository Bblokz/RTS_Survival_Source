// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "RTS_Survival/Music/RTSMusicTypes.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

struct FWorldBuilderShownTimer;
class ACPPController;
class UAudioComponent;
class UCameraShakeBase;
class URTSMusicManager;
class UW_MissionTimer;

/**
 * @brief What triggers have changed for the person at this PC and may have to take back: the clock on the screen, the
 * music and the held camera. UWorldBuilderMissionSubsystem owns it, on the PC of the second player too.
 */
class FWorldBuilderPlayerScreen
{
public:
	/**
	 * @brief Shows a clock that counts down and goes away by itself; it takes the place of the last one.
	 * @param Text What the clock is about, with the values of variables in it.
	 * @param Seconds What is left; nothing is shown when the time is over already.
	 */
	void ShowCountdown(const UWorld& World, const FString& Text, int32 Seconds);
	void HideCountdown();
	bool GetHasCountdown() const { return M_Countdown.IsValid(); }
	/** Shows a clock for each timer of the triggers, below the one of ShowCountdown, and takes away those that are not in the list. */
	void ShowTimers(const UWorld& World, const TArray<FWorldBuilderShownTimer>& Timers);
	/** @return What the clock of a timer says, or nothing when it has none. */
	FString GetClockOf(int32 Timer) const;

	void PlayMusic(const UWorld& World, EWorldBuilderMusic Music);
	/** Goes back to what played before the first PlayMusic. */
	void StopMusic(const UWorld& World);
	/** Lets the game choose the music by how much fighting there is; the music of PlayMusic goes on until StopMusic. */
	void SetMusicFollowsBattle(const UWorld& World, bool bFollows);
	bool GetMusicFollowsBattle(const UWorld& World) const;
	/** Lets music cues take over without changing which tracks the game's manager chooses. */
	void QuietFilmMusic(const UWorld& World, bool bIsQuiet);

	/**
	 * @brief Hides the interface and holds the camera, and gives both back by itself. Does nothing while it is held already,
	 * right after the last time, or while something else has the screen, like the intro or the end of the match.
	 * @param Seconds At most WorldBuilderTriggerLimits::MaxHoldSeconds.
	 */
	void HoldView(const UWorld& World, float Seconds);
	/** Gives the interface and the camera back at once. */
	void ReleaseView(const UWorld& World);
	/** Call when the match is decided: gives the view back and never holds it again, so that the end screen can come. */
	void EndHolds(const UWorld& World);
	/** Shakes the camera as a heavy gun beside it does; also while the view is held. */
	void Shake(const UWorld& World);
	/** The tour blocks gameplay shakes; its own cues still use the game's settings. Lasts as long as its piece in the film. */
	void ShakeDuringFilm(const UWorld& World, float Seconds);
	void StopFilmShake(const UWorld& World);
	bool GetIsHoldingView() const { return bM_IsHoldingView; }
	/** Hides the clock behind a camera flight or a title, as the interface is. */
	void SetHasFilm(bool bHasFilm);

	/** Call before the world goes away; the interface goes with it. */
	void Stop(const UWorld& World);

private:
	void FadeClocks() const;
	/** @param Timer FWorldBuilderShownTimer::Id. @return Its clock, a new one when it has none; null when it cannot be made. */
	UW_MissionTimer* FindOrAddClock(const UWorld& World, int32 Timer);
	/** The takeover of the view stops every shake; this lets them through again, with the one of a moment ago. */
	void AllowShakes(const UWorld& World);
	/** Music of a trigger that has played to its end has made way for that of the battle by itself. */
	void ForgetEndedMusic(const URTSMusicManager* Manager);
	/** @param Manager The music goes back to what played before it followed the battle. */
	void EndBattleMusic(const UWorld& World, URTSMusicManager* Manager);

	/** The clock of a timer, and what it says. */
	struct FClock
	{
		TWeakObjectPtr<UW_MissionTimer> Widget;
		FString Title;
		FString Text;
	};

	TWeakObjectPtr<UW_MissionTimer> M_Countdown;
	// By id of the timer.
	TMap<int32, FClock> M_Clocks;
	// Unset while the game chooses the music.
	TOptional<ERTSMusicType> M_MusicBefore;
	// Unset while the music does not follow the battle because of a trigger.
	TOptional<ERTSMusicType> M_MusicBeforeBattle;
	// The music of a trigger has to stop first.
	bool bM_IsBattleMusicWaiting = false;

	TWeakObjectPtr<UAudioComponent> M_QuietMusic;
	float M_VolumeBeforeFilm = 1.f;
	TWeakObjectPtr<UCameraShakeBase> M_FilmShake;

	bool bM_IsHoldingView = false;
	bool bM_HasFilm = false;
	bool bM_MayHoldView = true;
	// Below zero before the first one.
	double M_LastShakeSeconds = -1.0;
	double M_LastHoldSeconds = 0.0;
	FTimerHandle M_HoldTimerHandle;
};
