// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnSound.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"

#include "WorldBuilderFilmPreview.generated.h"

class UNiagaraComponent;
class UW_WorldBuilderFilmTitles;
class UWorldBuilderEditor;
class UWorldBuilderFilmShow;

/** An explosion or fire that the builder shows, and for which part of the film. */
struct FWorldBuilderPreviewEffect
{
	TWeakObjectPtr<UNiagaraComponent> Effect;
	float Start = 0.f;
	float End = 0.f;
};

/**
 * @brief Shows a film of the map in the builder, as a match would: what the camera sees at a time, and with UWorldBuilderFilmShow the
 * titles, sounds, light and effects. The map can change in between; the film then goes on with the change.
 */
UCLASS()
class UWorldBuilderFilmPreview : public UObject
{
	GENERATED_BODY()

public:
	/** Call right after creating it. @param Titles Where the titles are drawn; may be null. */
	void InitPreview(UWorldBuilderEditor& Editor, UW_WorldBuilderFilmTitles* Titles);
	/** Takes over the shots and pieces of a film as they are now; cheap when nothing changed. */
	void SetFilm(int32 Film);
	/** @param bIsPlaying False to show one moment, without sounds and effects. */
	void ShowAt(float Seconds, bool bIsPlaying);
	/** Stops the sounds and goes back to the light of the map. */
	void End(float FadeSeconds);
	/** @return What the camera sees; unset for a film without shots. */
	TOptional<FWorldBuilderView> GetViewAt(float Seconds) const;
	/** @return Whether the camera jumps between these times, so that it must not glide over hills. */
	bool GetIsCutBetween(float From, float To) const;
	float GetFilmSeconds() const { return M_FilmSeconds; }
	/** @return How far the camera is pushed aside now, as parts of its distance; zero without a shake. */
	FVector2D GetShake(float Seconds) const;
	const UWorldBuilderFilmShow* GetShow() const { return M_Show; }

private:
	void Restart();
	void ShowEffect(const FWorldBuilderFilmClip& Clip);
	/** Takes away what does not belong to this time of the film. */
	void RemoveEffects(float Seconds, bool bIsPlaying);

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderFilmShow> M_Show = nullptr;

	TWeakObjectPtr<UW_WorldBuilderFilmTitles> M_Titles;
	TArray<FWorldBuilderShot> M_Shots;
	// With the captions of the shots at the end.
	TArray<FWorldBuilderFilmClip> M_Clips;
	TArray<FWorldBuilderOwnSound> M_OwnSounds;
	TArray<FWorldBuilderPreviewEffect> M_Effects;
	float M_FilmSeconds = 0.f;
};
