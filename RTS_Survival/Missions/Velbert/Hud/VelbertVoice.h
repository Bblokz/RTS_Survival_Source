// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertCueQueue.h"

class ACPPController;
class USoundBase;
class UW_Portrait;
struct FVelbertCueLine;

/**
 * @brief Plays one line on the portrait of the player's HUD, by voice or as text, and knows whether that line is still
 * on. It only ever stops its own line, so the messages of other systems keep their place.
 */
class FVelbertVoice
{
public:
	void Start(ACPPController& Viewer);

	/**
	 * @brief Lets the subtitles of this map find the words of its lines. The change is on the widgets of this match
	 * only; the game's table stays the default everywhere else.
	 */
	void UseTranscriptsOfMap();

	EVelbertSpeaker GetSpeaker() const;

	/** @brief Replaces the mission's own line when one is on. @return False when nothing can be shown. */
	bool Play(const FVelbertCueLine& Line);

	/** @brief Ends the mission's own line. A text without a voice stays: stopping it could take a film's text along. */
	void StopOwnVoice();

private:
	class UPlayerPortraitManager* GetPortraits() const;
	bool GetIsOwnLineOn() const;

	TWeakObjectPtr<ACPPController> M_Viewer;
	// Null while a text without a voice is on.
	TWeakObjectPtr<USoundBase> M_Voice;
	bool bM_HasStartedLine = false;
	// World seconds. Another system's line may follow without a gap, so "something plays" is not enough.
	double M_EndsAt = 0.0;
	// The portrait that has the table already; a film brings its own.
	TWeakObjectPtr<UW_Portrait> M_Prepared;
};
