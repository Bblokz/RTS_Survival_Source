// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailCurve.h"
#include "ShieldRailTypes.h"

/** @brief One side of the track round a group of platforms, before anything about the ground is known. */
struct FShieldRailOutlineSide
{
	FShieldRailCurve Curve;
	// The regions it runs along; two for a shared side.
	TArray<int32> RegionIds;
};

/**
 * Works out where track round touching platforms would run: along the outside and once along each shared side. It copes
 * with platforms of different sizes that do not line up; a step too short for two bends becomes an S-bend.
 */
namespace ShieldRailLoopOutline
{
	/** @return The regions in groups that touch or leave only a lane for track, each group and the list sorted by id. */
	TArray<TArray<FShieldRailRegion>> GetTouchingGroups(const TArray<FShieldRailRegion>& Regions);

	/** @return Whether the concrete of two plates touches, with no lane for track between them. */
	bool GetDoPlatesTouch(const FShieldRailRegion& First, const FShieldRailRegion& Second);

	/** @return The regions in groups whose concrete touches, each group and the list sorted by id. */
	TArray<TArray<FShieldRailRegion>> GetPlateGroups(const TArray<FShieldRailRegion>& Regions);

	/** @param Group Regions that touch, as GetTouchingGroups gives them. */
	TArray<FShieldRailOutlineSide> GetSides(const TArray<FShieldRailRegion>& Group);
}
