// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class FShieldRailNetwork;

/**
 * @brief The ground under all rail track near a place, so that nothing is built on the rails. Make it once for a check and
 * ask it for as many boxes as needed. Track that is still to be laid and track that is cut count as well.
 */
struct FShieldRailTrackMask
{
	// Round the origin of a piece of field trench.
	static constexpr double TrenchHalfSize = 200.0;

	/**
	 * @brief Collects the track of every rail base round a place.
	 * @param World Where to look.
	 * @param Centre Middle of the area that will be asked about.
	 * @param Radius How far that area reaches.
	 */
	static FShieldRailTrackMask Make(const UWorld* World, const FVector2D& Centre, double Radius);
	/** @return Whether a box on the ground lies on track, for a single question. */
	static bool GetIsSiteOnTrack(const UWorld* World, const FTransform& Site, const FVector2D& HalfExtent);

	void AddNetwork(const FShieldRailNetwork& Network, const FVector2D& Centre, double Radius);
	bool GetIsOnTrack(const FVector2D& Centre, double YawDegrees, const FVector2D& HalfExtent) const;

private:
	// On the centre lines, about a metre apart.
	TArray<FVector2D> M_Points;
};
