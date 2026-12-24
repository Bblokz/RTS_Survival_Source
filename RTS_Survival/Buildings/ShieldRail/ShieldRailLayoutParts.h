// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailLayout.h"

/** Shared by the layout of plain track and of junctions. */
namespace ShieldRailLayoutParts
{
	/** @brief A place on a track's grid of sleepers. */
	struct FSleeperSpot
	{
		double Distance = 0.0;
		int32 GridIndex = 0;
	};

	/** @return The sleepers from one distance up to another; a sleeper right on the end belongs to the next stretch. */
	TArray<FSleeperSpot> GetSleeperSpots(double PieceStart, double From, double To);

	/** @return Whether a distance lies in one of the parts; X from, Y to. */
	bool GetIsInAny(const TArray<FVector2D>& Parts, double Distance);
	bool GetIsOnRange(const TArray<FShieldRailTrackRange>& Ranges, EShieldRailRangeKind Kind, double Distance);
	/** @return Whether a sleeper fits here: not in the plates of a crossing, nor in the sill at a platform's edge. */
	bool GetHasRoomForSleeper(const TArray<FShieldRailTrackRange>& Ranges, double Distance);

	/** @return Rise per centimetre of track, the same for the pieces on both sides of a distance. */
	double GetSlope(const FShieldRailCurve& Curve, double Distance);

	/** @return One of the three worn versions, always the same one for the same sleeper. */
	EShieldRailPieceType GetWornSleeper(int32 GridIndex);

	/** @param Slope Rise per centimetre in the direction of the yaw. */
	FShieldRailPiece MakeDetail(
		EShieldRailPieceType Type, EShieldRailLook Look, const FVector& Location, double Yaw, double Slope = 0.0);
	/** @return A detail on the centre line that follows its slope; it can face back along the track. */
	FShieldRailPiece MakeDetailOnTrack(
		EShieldRailPieceType Type, EShieldRailLook Look, const FShieldRailCurve& Curve, double Distance, bool bFacesBack,
		double HeightOffset = 0.0);
	void AddTiePlates(const FVector& SleeperLocation, double Yaw, double Slope, TArray<FShieldRailPiece>& OutPieces);

	/** @return A 400 piece bent along a part of a curve; the part must lie within one straight or one arc. */
	FShieldRailPiece MakeBentPiece(
		EShieldRailPieceType Type, EShieldRailLook Look, const FShieldRailCurve& Curve, double From, double To,
		double HeightOffset);
	/** @return A 400 piece over a part of a curve: stretched to the length on an even straight, otherwise bent. */
	FShieldRailPiece MakeTrackPiece(
		EShieldRailPieceType Type, EShieldRailLook Look, const FShieldRailCurve& Curve, const FVector2D& Range, bool bIsBend,
		double HeightOffset);
}
