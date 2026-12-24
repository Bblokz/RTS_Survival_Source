// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"

class ARTSFieldTrench;
class UWorld;

/** Where a shell went into the earth bank of a trench. */
struct FFieldTrenchBankHit
{
	TWeakObjectPtr<ARTSFieldTrench> Trench;
	FVector Location = FVector::ZeroVector;
	// Out of the earth.
	FVector Normal = FVector::UpVector;
};

/**
 * @brief The earth bank of one kit piece as a height over the ground, in the piece's own space. The bank in the meshes
 * has no collision, so it is computed here from the same profile (bank_height in generate_field_trenches.py).
 */
struct RTS_SURVIVAL_API FFieldTrenchBankShape
{
	FFieldTrenchBankShape(EFieldTrenchPiece Piece, EFieldTrenchKit Kit);

	/** @return Height of the bank's surface over a point; unset in the channel, past the foot and beyond a port. */
	TOptional<float> GetHeightAt(const FVector2D& LocalPoint) const;

	/** @return Whether a point lies between the walls of the piece, where there is no bank. */
	bool GetIsInChannel(const FVector2D& LocalPoint) const;

	float GetCrestHeight() const { return M_CrestHeightCm; }

private:
	struct FArm
	{
		FFieldTrenchSegment Line;
		// The ports at its ends: the bank stops there in one line, where the next piece goes on.
		TArray<FFieldTrenchPort, TInlineAllocator<2>> Ports;
	};

	TArray<FArm> M_Arms;
	// An end cap's bank runs round its only port, on the side the port points away from.
	TOptional<FFieldTrenchPort> M_CapPort;
	float M_CrestHeightCm = 0.0f;
	float M_CrestOuterCm = 0.0f;
	float M_FootCm = 0.0f;

	TOptional<float> GetDistanceToCentreline(const FVector2D& LocalPoint) const;
};

/** Lets shells burst on the earth heaped against the trenches; only AProjectile asks, so nothing else is blocked. */
namespace FieldTrenchEarthBank
{
	/**
	 * @brief Finds where a stretch of shell flight first goes into a bank from outside.
	 * @param Start Where the stretch starts; a shell already inside a bank there is not stopped by it.
	 * @param End Where it ends: the next thing the shell hits, if any.
	 * @param ShooterPlayer Banks of his own and his allies' trenches let the shell through.
	 */
	RTS_SURVIVAL_API bool TryFindShellEntry(
		const UWorld& World,
		const FVector& Start,
		const FVector& End,
		int32 ShooterPlayer,
		FFieldTrenchBankHit& OutHit);
}
