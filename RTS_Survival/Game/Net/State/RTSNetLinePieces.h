// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief One piece of a trench or of a barrier line (barbed wire, hedgehogs) as a client is told of it: what
 * it is, how far it is, where it lies on the ground and how long its rise out of the ground takes. The host
 * tells a piece when its state changes; the rise in between is played by the client.
 */
struct FRTSNetLinePiece
{
	// The piece type of a trench (EFieldTrenchPiece); zero for a barrier line.
	uint8 Type = 0;
	// EFieldTrenchPieceState or EBarbedWirePieceState, as the number of the enum.
	uint8 State = 0;
	// Whole centimetres from the line's actor, each within an int16.
	FIntVector RelativeLocationCm = FIntVector::ZeroValue;
	// 65536 steps to the full turn.
	uint16 Yaw = 0;
	// Half degrees, -127..127: a piece lies on a slope, never on a wall.
	int8 PitchHalfDegrees = 0;
	int8 RollHalfDegrees = 0;
	// The stretch along the piece in thousandths.
	uint16 LengthScaleMilli = 1000;
	// Tenths of a second the rise takes from start to end.
	uint16 RiseDeciSeconds = 0;

	bool operator==(const FRTSNetLinePiece& Other) const;

	/** @brief Fills the place fields from the piece's ground transform, relative to the line's actor. */
	void SetGroundTransform(const FTransform& GroundTransform, const FVector& LineLocation);
	/** @return The ground transform the fields describe (scale: the length scale along X). */
	FTransform MakeGroundTransform(const FVector& LineLocation) const;
};

/**
 * @brief Line pieces on the wire, as the extra of a runtime actor state: a count byte, a header byte the kind
 * gives its meaning (a trench: its kit and whether planned pieces are hidden), then 16 bytes per piece: type,
 * state, three int16 (low byte first), yaw uint16, pitch, roll, length scale uint16, rise time uint16. Pure.
 */
struct FRTSNetLinePieceWire
{
	static constexpr int32 MaxPieces = 38;
	static constexpr int32 BytesPerPiece = 16;
	static constexpr int32 HeaderBytes = 2;

	/** @brief Writes at most MaxPieces; the first ones, a longer line is cut off. */
	static void Write(const TArray<FRTSNetLinePiece>& Pieces, uint8 Header, TArray<uint8>& OutBytes);
	/** @return False when the bytes are not exactly a header and the pieces it counts, or count more than MaxPieces. */
	static bool TryRead(const uint8* Bytes, int32 NumBytes, TArray<FRTSNetLinePiece>& OutPieces, uint8& OutHeader);
};
