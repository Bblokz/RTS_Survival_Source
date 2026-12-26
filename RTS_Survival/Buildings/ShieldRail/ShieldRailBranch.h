// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTypes.h"

class FShieldRailNetwork;
struct FShieldRailTrack;

/** @brief A straight dead end that starts on a platform and joins the loop beside it, square to it. */
struct FShieldRailBranch
{
	// Where the buffer stop stands.
	FVector2D InnerEnd = FVector2D::ZeroVector;
	// Towards the loop, in degrees.
	double YawDegrees = 0.0;
	// From the inner end to the edge of the platform.
	double LengthOnPlatform = 0.0;
	// The part that is set in the floor; the bends of the junction begin after it.
	double SlabLength = 0.0;
	// The loop is looked for this far past the edge: it makes a small detour for a rock.
	double LargestReach = 0.0;
	EShieldRailTrackSource Source = EShieldRailTrackSource::Exit;
};

/** The tracks between a platform and the loop: the exit of the HQ's hall and the spurs of guns with an ammunition car. */
namespace ShieldRailBranches
{
	/** @return None when it was added to the network, which else stays as it was. */
	EShieldRailRefusal Lay(
		const FShieldRailBranch& Branch, const FShieldRailTerrain& Terrain, FShieldRailNetwork& InOutNetwork);
	/** @return Whether the far end of the track still hangs on the loop. */
	bool GetIsStillJoined(const FShieldRailNetwork& Network, const FShieldRailTrack& Track);
}
