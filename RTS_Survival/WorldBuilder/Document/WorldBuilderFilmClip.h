// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderStatement.h"

struct FWorldBuilderLighting;
struct FWorldBuilderShot;

/** The rows of the timeline below the camera. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderFilmTrack : uint8
{
	Title,
	Voice,
	Music,
	Sound,
	// Explosions, fire, light, fog and what else happens to the picture.
	World,
	Count
};

/** The ready-made looks of a title. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderTitlePreset : uint8
{
	// One line between two rules at the bottom, as the caption of a shot.
	Caption,
	// Large letters in the middle, with a smaller line below.
	Large,
	// A small line above a large one, such as Chapter 1 and its name.
	Chapter,
	// A place at the top and a date that types itself at the bottom left.
	PlaceAndDate,
	// Who speaks, and the words, at the bottom.
	Subtitle,
	// An order that types itself at the left.
	Order,
	// Red letters in the middle.
	Warning,
	// Slanted letters, with who said it below.
	Quote,
	Count
};

/** What a piece on the World row does. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderFilmEffect : uint8
{
	Explosion,
	Fire,
	// The sun goes to another place and brightness while the piece lasts, and stays there until the film ends.
	Light,
	// The same for the fog over the whole map.
	Fog,
	Shake,
	// From the picture to black; it stays black until the next FadeIn or the end of the film.
	FadeOut,
	// From black to the picture.
	FadeIn,
	Count
};

/** The colours of the flags on the ruler. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderMarkerColor : uint8
{
	Yellow,
	Red,
	Green,
	Blue,
	Purple,
	White,
	Count
};

namespace WorldBuilderFilmLimits
{
	// Of all films of a map together; a longer list in a file is refused.
	inline constexpr int32 MaxClips = 400;
	inline constexpr int32 MaxMarkers = 120;
	inline constexpr float MinClipSeconds = 0.1f;
	inline constexpr float MaxClipSeconds = 600.f;
	// Every shot at its longest still fits before this.
	inline constexpr float MaxStartSeconds = 6000.f;
	inline constexpr int32 MaxTextLength = 240;
	inline constexpr int32 MaxSecondTextLength = 80;
	inline constexpr int32 MaxNoteLength = 60;
	inline constexpr int32 MaxSoundIdLength = 80;
	inline constexpr float MaxVolume = 1.5f;
	inline constexpr float MaxFadeSeconds = 10.f;
}

/** One piece on the timeline of a film below the camera. Its track decides which of the values it uses. */
struct FWorldBuilderFilmClip
{
	EWorldBuilderFilmTrack Track = EWorldBuilderFilmTrack::Title;
	// The film that it belongs to: FWorldBuilderShot::Flight.
	int32 Film = 0;
	// From the start of the film.
	float Start = 0.f;
	float Seconds = 3.f;
	// Both within Seconds: how long it takes to come and to go.
	float FadeIn = 0.f;
	float FadeOut = 0.f;

	// Voices, music and sounds: FWorldBuilderSound::Id.
	FString SoundId;
	// Where in the sound the piece begins; more than 0 behind a cut. For a title: how long it was already read before the cut.
	float SoundOffset = 0.f;
	float Volume = 1.f;

	// Titles: what the player typed, without marks of any widget. *Words between stars* get the accent colour.
	EWorldBuilderTitlePreset Preset = EWorldBuilderTitlePreset::Large;
	FString Text;
	// The smaller line: a date, a speaker or a name; presets without one leave it out.
	FString SecondText;

	// The World row.
	EWorldBuilderFilmEffect Effect = EWorldBuilderFilmEffect::Explosion;
	// Explosions and fire.
	FVector2D Position = FVector2D::ZeroVector;
	EWorldBuilderExplosionSize ExplosionSize = EWorldBuilderExplosionSize::Medium;
	EWorldBuilderFireSize FireSize = EWorldBuilderFireSize::Medium;
	// As in FWorldBuilderLighting.
	float SunYaw = 0.f;
	float SunHeight = 45.f;
	float SunBrightness = 1.f;
	float FogDensity = 1.f;

	float GetEnd() const { return Start + Seconds; }
	bool GetIsHeard() const;

	/** Texts with other capitals are other texts. */
	bool operator==(const FWorldBuilderFilmClip& Other) const;
};

/** A flag on the ruler. Only the builder shows it. */
struct FWorldBuilderFilmMarker
{
	int32 Film = 0;
	float Seconds = 0.f;
	EWorldBuilderMarkerColor Color = EWorldBuilderMarkerColor::Yellow;
	FString Note;

	bool operator==(const FWorldBuilderFilmMarker& Other) const;
};

/** What the pieces of a film do at a time. Knows no level, so that the builder, a match and the tests can ask the same. */
namespace WorldBuilderFilmClips
{
	/** Brings every value within its limits, also numbers that are no numbers. */
	void KeepInLimits(FWorldBuilderFilmClip& Clip);
	void KeepInLimits(FWorldBuilderFilmMarker& Marker);
	/** @return The pieces of one film, in the order of the list. */
	TArray<FWorldBuilderFilmClip> ListFilm(const TArray<FWorldBuilderFilmClip>& Clips, int32 Film);
	/** @return From 0 to 1: how far a piece has come in and not gone yet; 0 before its start and from its end on. */
	float GetShown(const FWorldBuilderFilmClip& Clip, float Seconds);
	/**
	 * @brief How loud a piece is. Where two pieces of music overlap, the first goes while the second comes, also without fades
	 * of their own.
	 * @param Clips The pieces of one film.
	 * @param Index Of the piece in that list.
	 * @param Seconds Since the start of the film.
	 * @return From 0 to FWorldBuilderFilmClip::Volume.
	 */
	float GetLoudness(const TArray<FWorldBuilderFilmClip>& Clips, int32 Index, float Seconds);
	/** @return Whether a piece changes the light or the fog of the map. */
	bool GetHasLight(const TArray<FWorldBuilderFilmClip>& Clips);
	/**
	 * @brief The light at a time: the pieces change it one after the other, by when they begin.
	 * @param Clips The pieces of one film.
	 * @param Before What the map has without the film, as WorldBuilderLight::GetShown gives it.
	 * @param Seconds Since the start of the film.
	 */
	FWorldBuilderLighting GetLightAt(const TArray<FWorldBuilderFilmClip>& Clips, const FWorldBuilderLighting& Before, float Seconds);
	/** @return How black the picture is, from 0 to 1. */
	float GetBlackAt(const TArray<FWorldBuilderFilmClip>& Clips, float Seconds);
	/**
	 * @brief The captions that shots have themselves, as titles, for a picture of the film in the builder.
	 * @param Shots Those of one film.
	 */
	TArray<FWorldBuilderFilmClip> MakeCaptions(const TArray<FWorldBuilderShot>& Shots);
	/** @return Whether games from before the timeline would read the films of a map wrongly. */
	bool GetNeedsTimelineGame(const TArray<FWorldBuilderShot>& Shots, const TArray<FWorldBuilderFilmClip>& Clips,
	                          const TArray<FWorldBuilderFilmMarker>& Markers);
}
