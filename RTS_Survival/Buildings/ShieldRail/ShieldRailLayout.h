// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailTypes.h"

/**
 * @brief One mesh of the track, ready to be shown.
 * Straight pieces and details have a transform. Bent pieces are given by their two ends instead.
 */
struct FShieldRailPiece
{
	EShieldRailPieceType Type = EShieldRailPieceType::Bed_400;
	EShieldRailLook Look = EShieldRailLook::Built;
	bool bIsBent = false;

	FTransform Transform = FTransform::Identity;

	FVector Start = FVector::ZeroVector;
	FVector StartTangent = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	FVector EndTangent = FVector::ZeroVector;
	// Scale of the mesh across the track and in height, at both ends.
	FVector2D StartScale = FVector2D::UnitVector;
	FVector2D EndScale = FVector2D::UnitVector;

	/** @return The same number for the same piece in the same place, to a tenth of a centimetre. */
	uint64 GetKey() const;
	FVector GetLocation() const { return bIsBent ? Start : Transform.GetLocation(); }
};

/** @brief What to leave out of a layout. */
struct FShieldRailLayoutOptions
{
	// Tie plates and joint bars; they double the instance count and are hardly seen in a preview.
	bool bHasSmallDetails = true;
};

namespace ShieldRailLayout
{
	/**
	 * @brief Lays out the pieces of a whole network. The same network always gives the same list, and a change of the
	 * network only changes pieces near it.
	 */
	TArray<FShieldRailPiece> MakeLayout(
		const FShieldRailNetwork& Network, const FShieldRailLayoutOptions& Options = FShieldRailLayoutOptions());

	/** @brief Lays out a track that could not be added to the network, with the parts that are to blame marked refused. */
	TArray<FShieldRailPiece> MakeRefusedLayout(const FShieldRailCurve& Curve, const TArray<FShieldRailFailure>& Failures);
}
