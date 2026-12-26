// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/PortraitSubtitleTypes.h"

class ACPPController;
class UCoopCueCatalogue;
class UW_Portrait;
struct FCoopFilmCut;

/** A line without a recording that belongs on the screen at one moment of a film. */
struct FCoopParisFilmMoment
{
	uint16 Cue = 0;
	// Seconds since the first word, and how long the shot leaves for all of them.
	float Spoken = 0.f;
	float Available = 0.f;
};

/**
 * @brief Shows the words of film lines that are not recorded yet, with the portrait and in step with the film clock.
 * Berlin's film scene is silent about a shot without a sound; a recorded line plays there and this stays out of it.
 */
class FCoopParisFilmLine
{
public:
	void Start(ACPPController& Viewer, const UCoopCueCatalogue* Catalogue);
	/** @param Moment Unset takes the words off the screen. */
	void Show(const TOptional<FCoopParisFilmMoment>& Moment);

	/** @param Offset Milliseconds into the film. @return Unset when no unrecorded line belongs there. */
	static TOptional<FCoopParisFilmMoment> Find(const FCoopFilmCut& Cut, ECoopParisFilm Film, int64 Offset);
	/** @return The words with their times, sped up when the shot is too short to type them at the usual pace. */
	static TArray<FCinematicTranscriptSentence> Fit(const FString& Text, float AvailableSeconds);

private:
	void Open(const FCoopParisFilmMoment& Moment);
	void Hide();

	TWeakObjectPtr<ACPPController> M_Viewer;
	TWeakObjectPtr<const UCoopCueCatalogue> M_Catalogue;
	TWeakObjectPtr<UW_Portrait> M_Portrait;
	// The subtitle box reads the time through this and may outlive the film.
	TSharedPtr<float> M_Seconds;
	uint16 M_Cue = 0;
};
