// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UAudioComponent;
class USoundClass;
class USoundBase;
class UWorldBuilderSoundList;
enum class EWorldBuilderFilmTrack : uint8;
struct FWorldBuilderOwnSound;
struct FWorldBuilderSound;

/** A sound of a film, from the game or from the player. Valid as long as the lists that it was found in do not change. */
struct FWorldBuilderFoundSound
{
	// Exactly one of the two.
	const FWorldBuilderSound* OfGame = nullptr;
	const FWorldBuilderOwnSound* Own = nullptr;

	FText GetName() const;
	/** @return 0 when it is not known. Of a loop: once around. */
	float GetSeconds() const;
	bool GetLoops() const;
	/** @return What WorldBuilderFilmTimeline::Trim needs: 0 for a loop. */
	float GetTrimSeconds() const { return GetLoops() ? 0.f : GetSeconds(); }
	const TArray<uint8>& GetPeaks() const;
	/** @return What every piece with this sound is multiplied with. */
	float GetVolume() const;
};

namespace WorldBuilderSoundFinder
{
	/** @param Sounds Null when the list of the game is missing. @return Unset when neither has it. */
	TOptional<FWorldBuilderFoundSound> Find(const FString& Id, const UWorldBuilderSoundList* Sounds, const TArray<FWorldBuilderOwnSound>& OwnSounds);
	/**
	 * @brief Starts a sound without a place, for a film or to listen to it.
	 * @param Loudness Without FWorldBuilderFoundSound::GetVolume, which is added here.
	 * @param FromSeconds In the sound; for a loop also behind its end.
	 * @return A component for Stop; null when the sound is over there, cannot play or there is no audio device.
	 */
	UAudioComponent* Play(UWorld& World, const FWorldBuilderFoundSound& Sound, float Loudness, float FromSeconds);
	/**
	 * @brief Silences a sound and takes it away. Use it for every sound of a film: the engine makes the world the owner of a sound without
	 * a place, and destroying the component of a sound with an owner lets it play on to its end.
	 */
	void Stop(UAudioComponent* Sound);
	/** @return What an imported sound of this row belongs to, so that the volume sliders of the game count. */
	USoundClass* GetSoundClass(EWorldBuilderFilmTrack Track);
}
