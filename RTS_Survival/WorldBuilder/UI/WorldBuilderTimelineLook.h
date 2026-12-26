// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmTimeline.h"

class FWorldBuilderTimelineView;

/** Geometry shared by the timeline painter and pointer handling. */
namespace WorldBuilderTimelineLook
{
	inline constexpr int32 CameraRow = 0;
	inline constexpr int32 RowCount = 1 + static_cast<int32>(EWorldBuilderFilmTrack::Count);

	enum class EPart : uint8
	{
		None,
		Ruler,
		Row,
		Piece,
		Marker,
		Overview,
		OverviewWindow,
		OverviewStart,
		OverviewEnd
	};

	/** Local coordinates at the current widget size. */
	struct FLayout
	{
		/**
		 * @param LaneCounts How many pieces lie below each other in every row; a row with more of them is higher. Empty counts as one.
		 * @param Pixel How large a pixel of the screen is here. Rows and gaps are whole pixels, so that all gaps look the same.
		 */
		FLayout(const FVector2D& Size, double NamesWidth, TConstArrayView<int32> LaneCounts = {}, double Pixel = 1.0);

		double Left;
		double Right;
		// Between all parts below each other.
		double Gap;
		double RulerBottom;
		double OverviewTop;
		double Bottom;
		double CameraHeight;
		double RowTops[RowCount] = {};
		double RowHeights[RowCount] = {};

		FBox2D Ruler() const;
		FBox2D Row(int32 Index) const;
		FBox2D Rows() const;
		FBox2D Overview() const;
		double LaneHeight(int32 RowIndex, int32 LaneCount) const;
	};

	/** The unclipped ends remain available for trimming even when only the middle is visible. */
	struct FPiece
	{
		FWorldBuilderFilmItem Item;
		FBox2D Bounds = FBox2D(ForceInit);
		int32 Row = INDEX_NONE;
	};

	struct FHit
	{
		EPart Part = EPart::None;
		FWorldBuilderFilmItem Item;
		EWorldBuilderFilmGrip Grip = EWorldBuilderFilmGrip::Body;
	};

	int32 GetRow(EWorldBuilderFilmTrack Track);
	FBox2D Rect(double Left, double Top, double Right, double Bottom);
	FBox2D Intersect(const FBox2D& First, const FBox2D& Second);
	bool Contains(const FBox2D& Bounds, const FVector2D& Point);
	double TimeX(const FLayout& Layout, const FWorldBuilderTimelineView& View, float Seconds);

	/**
	 * @brief Keeps trim edges tied to the actual ends, including when a piece scrolls partly off screen.
	 * @param Row The full row.
	 * @param Lane The piece's lane, starting at zero.
	 * @param LaneCount How many lanes share this row.
	 * @param StartX The actual start, in local units.
	 * @param EndX The actual end, in local units.
	 * @return The unscrolled bounds, or an invalid rectangle for an unusable piece.
	 */
	FBox2D Piece(const FBox2D& Row, int32 Lane, int32 LaneCount, double StartX, double EndX);
	FBox2D Marker(const FLayout& Layout, double X, double NoteWidth);
	FBox2D PlayheadHandle(const FLayout& Layout, double X);
	double OverviewX(const FLayout& Layout, float Duration, float Seconds);
	float OverviewSeconds(const FLayout& Layout, float Duration, double X);
	FBox2D OverviewWindow(const FLayout& Layout, float Duration, float Start, float End);

	/**
	 * @brief Matches the visible target, including the topmost flag and the true ends of a piece.
	 * @param Layout The current widget geometry.
	 * @param Point The mouse in local units.
	 * @param Pieces Pieces and markers in paint order.
	 * @param Window The overview's visible window.
	 * @return The target and, for a piece, the grip under the pointer.
	 */
	FHit FindHit(const FLayout& Layout, const FVector2D& Point, TConstArrayView<FPiece> Pieces, const FBox2D& Window);

	/**
	 * @brief Samples the portion of a sound that survives a trim or split.
	 * @param Peaks The sound's equally spaced peak samples.
	 * @param Duration The length of one pass of the sound.
	 * @param SourceSeconds The time in the sound, including the piece's offset.
	 * @param Volume The piece's gain.
	 * @param bLoops Whether playback wraps at the end of the source.
	 * @return A peak from zero to one that fits in the lane.
	 */
	float WavePeak(TConstArrayView<uint8> Peaks, float Duration, float SourceSeconds, float Volume, bool bLoops);
}
