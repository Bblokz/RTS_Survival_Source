// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Music/RTSMusicTypes.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

class UW_MissionTimer;

/**
 * @brief What triggers have changed for the person at this PC and may have to take back: the clock on the screen and the
 * music. UWorldBuilderMissionSubsystem owns it, on the PC of the second player too.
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

	void PlayMusic(const UWorld& World, EWorldBuilderMusic Music);
	/** Goes back to what played before the first PlayMusic. */
	void StopMusic(const UWorld& World);

private:
	TWeakObjectPtr<UW_MissionTimer> M_Countdown;
	// Unset while the game chooses the music.
	TOptional<ERTSMusicType> M_MusicBefore;
};
