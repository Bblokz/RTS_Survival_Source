// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailPaths.h"

/** Track beside a line on which a car waits while another one drives by. */
enum class EShieldRailPassingKind : uint8
{
	// Joined to the line at both ends, for a car that comes from either side.
	Bay,
	// Joined at one end, for one car. Of two cars that meet, one always comes from the side it opens to.
	Siding
};

/** @brief Where the player wants a passing track. */
struct FShieldRailPassingRequest
{
	EShieldRailPassingKind Kind = EShieldRailPassingKind::Bay;
	// Near the line, on the side where the track has to come.
	FVector2D Point = FVector2D::ZeroVector;
	// How far the line may be from the point.
	double Reach = 1500.0;
	// Lets a siding open to the other side.
	bool bIsFlipped = false;
	// Only beside links to islands, never beside the loops, which make way for new plates.
	bool bOnlyLinks = false;
};

/** Ready-made passing tracks: their shape is fixed, and they slide along the line to where they fit. */
namespace ShieldRailPassing
{
	/** @return Length of straight line that one takes up, its switches included. */
	double GetLineLength(EShieldRailPassingKind Kind);
	/** @return Length of the new track, which is what is paid for. */
	double GetTrackLength(EShieldRailPassingKind Kind);

	/**
	 * @brief Plans a passing track beside the line nearest to a point.
	 * @param Network The base as it is.
	 * @param Request What and where.
	 * @param Terrain Ground and blocked areas, the platforms included.
	 * @return Refused as NotConnected when there is no line within reach.
	 */
	FShieldRailTrackPlan Plan(
		const FShieldRailNetwork& Network, const FShieldRailPassingRequest& Request, const FShieldRailTerrain& Terrain);
}
