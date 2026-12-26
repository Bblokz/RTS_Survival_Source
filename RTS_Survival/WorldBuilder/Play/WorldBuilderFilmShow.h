// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "WorldBuilderFilmCues.h"

#include "WorldBuilderFilmShow.generated.h"

class UAudioComponent;
class UW_WorldBuilderFilmTitles;
class UWorldBuilderSoundList;
struct FStreamableHandle;

/** What a film can do to the place where it plays; the builder and the match each have their own ways. All may be unset. */
struct FWorldBuilderFilmStage
{
	/** @return The light without the film, as numbers. */
	TFunction<FWorldBuilderLighting()> GetLight;
	/** Shows another light for as long as the film plays. */
	TFunction<void(const FWorldBuilderLighting&)> ShowLight;
	/** Goes back to the light without the film. */
	TFunction<void()> ResetLight;
	/** An explosion or a fire, at a place on the map. */
	TFunction<void(const FWorldBuilderFilmClip&)> ShowEffect;
	TFunction<void()> Shake;
	/** The music of the game makes way for that of the film, and comes back. */
	TFunction<void(bool bIsQuiet)> QuietMusic;
	// Where the titles are drawn; the film shows and hides them and never adds them to a screen.
	TWeakObjectPtr<UW_WorldBuilderFilmTitles> Titles;
};

/**
 * @brief Plays everything of a film but its camera: titles, voices, music, sounds, light and effects. Whoever moves the camera calls
 * ShowAt with the same clock. The builder's cutting room, a match alone and each PC of a co-op match use it.
 */
UCLASS()
class UWorldBuilderFilmShow : public UObject
{
	GENERATED_BODY()

public:
	/** @param Clips The pieces of one film. @param FilmSeconds How long its shots take. */
	void Begin(UWorld& World, const TArray<FWorldBuilderFilmClip>& Clips, float FilmSeconds, FWorldBuilderFilmStage Stage);
	/** @param bIsPlaying False to show one moment: titles, light and black, without sounds and effects. */
	void ShowAt(float Seconds, bool bIsPlaying);
	/** @param FadeSeconds How long the sounds take to go; the light and the titles go at once. */
	void End(float FadeSeconds);
	bool GetIsShowing() const { return bM_IsShowing; }
	/** @return How many sounds play now. */
	int32 GetSoundCount() const { return M_Sounds.Num(); }

protected:
	virtual void BeginDestroy() override;

private:
	void StartSound(int32 Clip, float SoundSeconds);
	void StopSound(int32 Clip, float FadeSeconds);
	void UpdateLoudness(float Seconds);
	void UpdateLight(float Seconds);
	void DoEffect(const FWorldBuilderFilmClip& Clip) const;

	TWeakObjectPtr<UWorld> M_World;
	FWorldBuilderFilmStage M_Stage;
	FWorldBuilderFilmCues M_Cues;
	// By place of the piece in the list of the film.
	UPROPERTY()
	TMap<int32, TObjectPtr<UAudioComponent>> M_Sounds;

	// Keeps the sounds of the film loaded.
	TSharedPtr<FStreamableHandle> M_LoadedSounds;
	// Set while a piece changes the light.
	TOptional<FWorldBuilderLighting> M_LightBefore;

	bool bM_IsShowing = false;
	bool bM_HasOwnLight = false;
	bool bM_HasMusic = false;
};
