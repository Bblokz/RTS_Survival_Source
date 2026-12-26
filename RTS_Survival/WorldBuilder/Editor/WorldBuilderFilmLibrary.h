// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnSound.h"

class UWorldBuilderSoundList;

/** Everything that the player can drag to the timeline: one line of the list at the left of the cutting room. */
struct FWorldBuilderLibraryItem
{
	// The row that it goes on.
	EWorldBuilderFilmTrack Track = EWorldBuilderFilmTrack::Sound;
	FText Name;
	FText Group;
	FString Words;
	// What the timeline gets; its film and start are filled in later.
	FWorldBuilderFilmClip Clip;
	// Of the whole sound; 0 for a title or an effect.
	float SoundSeconds = 0.f;
};

/** The list at the left of the cutting room, and its search. */
namespace WorldBuilderFilmLibrary
{
	/**
	 * @brief Puts the map's sounds first in each sound track.
	 * @param Sounds The game's catalog, which may be missing.
	 * @param OwnSounds The map's recordings.
	 * @return Titles, voices, music, sounds and effects, in that order.
	 */
	TArray<FWorldBuilderLibraryItem> MakeAll(const UWorldBuilderSoundList* Sounds, const TArray<FWorldBuilderOwnSound>& OwnSounds);
	/** @return Whether the displayed ids, names and tracks still fit the map. */
	bool GetHasSameOwnSounds(const TArray<FWorldBuilderLibraryItem>& Items, const TArray<FWorldBuilderOwnSound>& OwnSounds);
	/**
	 * @brief Finds the lines that have every word of the search, in their name, group, words or the name of their row; capitals and
	 * accents do not count. A line whose name begins with the search comes first, then one with a word that does, then the others.
	 * @param Track Only this row; unset for all of them.
	 * @return Places in Items.
	 */
	TArray<int32> Search(const TArray<FWorldBuilderLibraryItem>& Items, const FString& Text, const TOptional<EWorldBuilderFilmTrack>& Track);
	/** @return Such as Voices. */
	FText GetTrackName(EWorldBuilderFilmTrack Track);
	FText GetPresetName(EWorldBuilderTitlePreset Preset);
	FText GetEffectName(EWorldBuilderFilmEffect Effect);
	/** @return What a piece is called on the timeline: its words, the name of its sound, or its effect with its size. */
	FText GetClipName(const FWorldBuilderFilmClip& Clip, const UWorldBuilderSoundList* Sounds, const TArray<FWorldBuilderOwnSound>& OwnSounds);
}
