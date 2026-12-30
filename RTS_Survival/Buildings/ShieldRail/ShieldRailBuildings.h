// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTypes.h"

enum class EBuildingExpansionType : uint8;

/** @brief A building that can be bought with its region: what is spawned and how it stands on its platform. */
struct FShieldRailBuilding
{
	EBuildingExpansionType Type;
	// Below Blueprints/Buildings/BuildingExpansions; the version without a plateau, because the platform replaces it.
	const TCHAR* Asset = nullptr;
	// What the building covers, in the actor's own axes, with what has to stay clear for it.
	FVector2D FootprintCentre = FVector2D::ZeroVector;
	FVector2D FootprintHalf = FVector2D::ZeroVector;
	// The closed side of the building, where the track strip of an island lies: 0 to 3 are +X, +Y, -X and -Y.
	int32 StripSide = 0;
	// How far track for an ammunition car comes in over the -X edge, through the origin of the actor; zero without one.
	double SpurLength = 0.0;
	// True when the origin lies on top of the plate instead of on the ground that the plate raises.
	bool bIsOriginOnPlate = false;
	// A second dead end, in the axes of the platform; only for a building that has the first one.
	FShieldRailSecondSpur SecondSpur;

	FString GetClassPath() const;
	/** @return The mesh on the deck of its ammunition car, which lies beside the building. */
	FString GetLoadPath() const;
	bool GetHasSpur() const { return SpurLength > 0.0; }
	/** @return Whether it is a gun that reloads from an ammunition car of its own. */
	bool GetHasOwnAmmoCar() const;
	/** @return Whether track from the edge of the map comes to it, see ShieldRailSupplyRoute. */
	bool GetHasSupplyLine() const;
	/** @return The platform, in the actor's own axes. */
	FBox2D GetPlate() const;
	/** @return The platform of this building when its actor stands there. */
	FShieldRailRegion MakeRegion(int32 RegionId, const FVector2D& ActorLocation, double ActorYawDegrees) const;
	/** @return Where the actor stands when its platform lies there. */
	FVector2D GetActorLocation(const FVector2D& PlateCentre, double ActorYawDegrees) const;
};

namespace ShieldRailBuildings
{
	// From the building to the edge of the platform, enough for the cut corners.
	constexpr double PlateMargin = 350.0;
	// On the strip side; the track lies 650 from the edge there.
	constexpr double StripMargin = 960.0;
	// Around the middle of the deployed HQ truck.
	const FVector2D HQHalfExtent(2000.0, 2000.0);

	const TArray<FShieldRailBuilding>& GetAll();
	const FShieldRailBuilding* Find(EBuildingExpansionType Type);
	/** @return A plate with nothing on it: its footprint is the room for guns, and it has no class to spawn. */
	const FShieldRailBuilding& GetEmptyPlate();
	FShieldRailRegion MakeHQRegion(int32 RegionId, const FVector2D& Location, double YawDegrees);
}
