// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderFilmClip.h"

struct FWorldBuilderMission;

enum class EWorldBuilderFilmItem : uint8
{
	None,
	Shot,
	Clip,
	Marker
};

/** Something on the timeline: its place in FWorldBuilderMission::Shots, FilmClips or FilmMarkers. */
struct FWorldBuilderFilmItem
{
	EWorldBuilderFilmItem Kind = EWorldBuilderFilmItem::None;
	int32 Index = INDEX_NONE;

	bool GetIsSet() const { return Kind != EWorldBuilderFilmItem::None; }
	bool operator==(const FWorldBuilderFilmItem& Other) const = default;
};

/** The part of a piece that the mouse holds. */
enum class EWorldBuilderFilmGrip : uint8
{
	Body,
	StartEdge,
	EndEdge
};

/** Where a dragged time ends up. */
struct FWorldBuilderFilmSnap
{
	float Seconds = 0.f;
	// The time that it was pulled to; unset when nothing was near.
	TOptional<float> Line;
};

/**
 * The edits of the timeline as plain functions of a mission: they know no screen, no undo and no selection, so that the tests can
 * ask all of them. FWorldBuilderFilmEditor calls them. Everything they leave behind is within the limits.
 */
namespace WorldBuilderFilmTimeline
{
	// Reading.
	/** @return Whether the item is there. */
	bool GetIsValid(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item);
	/** @return The film of an item, or INDEX_NONE. */
	int32 GetFilm(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item);
	/** @return When it starts in its film; for a shot that follows from those before it. */
	float GetStart(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item);
	/** @return How long it is; 0 for a marker. */
	float GetSeconds(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item);
	/** @return How long the shots of a film take together. The film ends there, whatever still goes on in other rows. */
	float GetFilmSeconds(const FWorldBuilderMission& Mission, int32 Film);
	/** @return Up to where there is something on the timeline: the end of the shots or of the last piece. */
	float GetLastSeconds(const FWorldBuilderMission& Mission, int32 Film);
	/**
	 * @brief A long music track below a short film would leave the film a sliver, so what sticks out past its end does not count.
	 * @return Up to where the timeline shows when it shows everything: the end of the film, or of what only begins after that.
	 */
	float GetShownSeconds(const FWorldBuilderMission& Mission, int32 Film);
	/** @return The shot on the screen at a time, as a place in Mission.Shots; the last one from the end on; INDEX_NONE without any. */
	int32 FindShotAt(const FWorldBuilderMission& Mission, int32 Film, float Seconds);
	/**
	 * @brief Puts pieces that overlap below each other.
	 * @return For each piece of Mission.FilmClips of this film and track its lane, from 0 on, as low as possible, in order of start.
	 */
	TMap<int32, int32> FindLanes(const FWorldBuilderMission& Mission, int32 Film, EWorldBuilderFilmTrack Track);
	/**
	 * @brief The magnet: pulls a time to an edge of a shot or piece, to a marker, to the playhead or to the start of the film.
	 * @param Ignored Its own edges do not count, because it is what moves.
	 * @param Playhead Unset when the playhead itself moves.
	 * @param Reach How near something has to be, in seconds.
	 */
	FWorldBuilderFilmSnap Snap(const FWorldBuilderMission& Mission, int32 Film, float Seconds, const FWorldBuilderFilmItem& Ignored,
	                           const TOptional<float>& Playhead, float Reach);
	/** The same for a piece that moves as a whole: whichever of its two ends is nearer to something counts. @return Its new start. */
	FWorldBuilderFilmSnap SnapPiece(const FWorldBuilderMission& Mission, int32 Film, float Start, float Seconds,
	                                const FWorldBuilderFilmItem& Ignored, const TOptional<float>& Playhead, float Reach);

	// Changing.
	/** @return The new piece, or none when the map has no room for one more. */
	FWorldBuilderFilmItem AddClip(FWorldBuilderMission& Mission, const FWorldBuilderFilmClip& Clip);
	FWorldBuilderFilmItem AddMarker(FWorldBuilderMission& Mission, const FWorldBuilderFilmMarker& Marker);
	/** @param Place Among the shots of the film: 0 for the first. */
	FWorldBuilderFilmItem AddShot(FWorldBuilderMission& Mission, const FWorldBuilderShot& Shot, int32 Place);
	/** Shots behind a removed shot move up; pieces in other rows stay where they are. */
	void Remove(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item);
	/** Of a piece or marker; a shot has no start of its own. */
	void SetStart(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, float Seconds);
	/** Puts a shot in another place of its film. @param Place As for AddShot, with the shot itself taken out. @return Where it is now. */
	FWorldBuilderFilmItem MoveShot(FWorldBuilderMission& Mission, int32 Index, int32 Place);
	/** @return The place among the other shots of its film where a shot lands when its middle is dropped at this time. */
	int32 FindPlaceFor(const FWorldBuilderMission& Mission, int32 Index, float MiddleSeconds);
	/**
	 * @brief Pulls an edge. The other edge stays where it is; the start of a sound goes with what is heard, so a sound cannot begin
	 * before its own start.
	 * @param Seconds Where the edge should be, from the start of the film.
	 * @param SoundSeconds How long the sound of the piece is; a piece cannot go on behind its end. 0 when it has none or loops.
	 */
	void Trim(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, EWorldBuilderFilmGrip Grip, float Seconds,
	          float SoundSeconds);
	/**
	 * @brief The blade: makes two pieces of one. Together they look and sound as the one before, and a cut shot does not jump.
	 * @param Seconds From the start of the film.
	 * @return The piece behind the cut; none when the cut is outside of the piece or leaves one that is too short, or when the map has
	 * no room for one more.
	 */
	FWorldBuilderFilmItem Split(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, float Seconds);
	/** Puts a copy of a piece right behind it, or of a shot as the next shot. @return The copy, or none without room. */
	FWorldBuilderFilmItem Duplicate(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item);
}
