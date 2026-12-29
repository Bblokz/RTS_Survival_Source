// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class IShieldRailHQBay;
enum class EBuildingExpansionType : uint8;
struct FRTSNavKeepClearLane;

/** @brief Where a bay stands on the plate of the HQ, in the axes of the HQ's building: X to the front, Y to the drop-off. */
struct FShieldRailHQBayPlace
{
	EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(0);
	// Below the folder of the building expansions, without extension.
	const TCHAR* Asset = TEXT("");
	// The middle of the place, on the plate; the origin of the bay's actor.
	FVector Middle = FVector::ZeroVector;
	// The open side of the bay, its own X, over the edge of the plate.
	double YawDegrees = 0.0;
	// From its open side to the back, and across.
	FVector2D Size = FVector2D::ZeroVector;
	// Vehicles drive in; infantry walks where vehicles cannot, and needs no lane.
	bool bTakesVehicles = false;

	FString GetClassPath() const;
	/** @param Building Where the building of the HQ stands. */
	FTransform GetSite(const FTransform& Building) const;
	/** @return What a footprint leaves open for vehicles: from behind the middle to past the track before the bay. */
	FRTSNavKeepClearLane GetWayIn(const FTransform& Building) const;
};

/** The bays a player can add to the HQ of a Shield rail base, one of each. See UShieldRailHQBaysComponent. */
namespace ShieldRailHQBays
{
	const TArray<FShieldRailHQBayPlace>& GetPlaces();
	/** @return Null for anything that is no bay. */
	const FShieldRailHQBayPlace* Find(EBuildingExpansionType Type);
	/** @return The part of a building that takes units in; null for one that is no working bay. */
	IShieldRailHQBay* FindWorks(const AActor& Building);
	/** @return Whether a building is a bay that has a unit inside now. */
	bool GetIsServing(const AActor& Building);
	/** @return The ways in of all bays, for the footprint of the HQ. */
	TArray<FRTSNavKeepClearLane> GetWaysIn(const FTransform& Building);
	/** @return The way into a bay that stands at its place, for its own footprint; empty for one without vehicles. */
	TArray<FRTSNavKeepClearLane> GetWayIntoBay(EBuildingExpansionType Type, const FTransform& Bay);
}
