// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTypes.h"

struct FShieldRailBuilding;

enum class EShieldRailSiteKind : uint8
{
	// Beside a platform of the base round the HQ; the loop grows round it.
	Loop,
	// Against the plate of an island, on its track entry.
	SharedIsland,
	// By itself, with a link of its own.
	Island
};

/** @brief A place that a region could take, worked out from the platforms alone. */
struct FShieldRailSite
{
	EShieldRailSiteKind Kind = EShieldRailSiteKind::Loop;
	FShieldRailRegion Region;
	FVector2D ActorLocation = FVector2D::ZeroVector;
	double ActorYawDegrees = 0.0;
};

/** @brief What the places are wanted for. */
struct FShieldRailSiteQuery
{
	int32 RegionId = INDEX_NONE;
	// Islands are looked for round these points, such as a deposit; empty looks round the HQ.
	TArray<FVector2D> IslandAnchors;
	// How far from an anchor the middle of an island may lie.
	FVector2D IslandRange = FVector2D(5200.0, 13000.0);
};

/** Lists the places where a building with its region fits a Shield base: for the AI, and for hints to a player. */
namespace ShieldRailSites
{
	/**
	 * @brief Lists places that keep off every other platform. Ground, obstacles and the track itself are not looked at:
	 * try the good ones with ShieldRailBaseBuilder::UpdateBase.
	 * @param Building What has to stand there.
	 * @param Regions The base as it is.
	 * @param Query Where islands may lie.
	 * @return The places, the loop first, then shared islands, then new ones.
	 */
	TArray<FShieldRailSite> GetSites(
		const FShieldRailBuilding& Building, const TArray<FShieldRailRegion>& Regions, const FShieldRailSiteQuery& Query);
}
