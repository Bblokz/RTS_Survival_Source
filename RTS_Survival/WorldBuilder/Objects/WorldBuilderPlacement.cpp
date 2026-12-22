// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPlacement.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderPlacementPrivate
{
	constexpr double SlopeSampleCm = 150.0;

	FVector GetGroundNormal(const UWorldBuilderTerrain& Terrain, const FVector& Location)
	{
		const FVector North(SlopeSampleCm, 0.0, 0.0);
		const FVector East(0.0, SlopeSampleCm, 0.0);
		const double RiseX = Terrain.GetGroundZ(Location + North) - Terrain.GetGroundZ(Location - North);
		const double RiseY = Terrain.GetGroundZ(Location + East) - Terrain.GetGroundZ(Location - East);
		return FVector(-RiseX, -RiseY, 2.0 * SlopeSampleCm).GetSafeNormal();
	}
}

FTransform WorldBuilderPlacement::GetObjectTransform(const UWorldBuilderTerrain& Terrain,
                                                     const FWorldBuilderCatalogEntry& Entry,
                                                     const FWorldBuilderObject& Object)
{
	FVector Location(Object.Position, 0.0);
	Location.Z = Terrain.GetGroundZ(Location) + Object.LiftCm;
	FQuat Rotation = FRotator(0.0, Object.Yaw, 0.0).Quaternion();
	if (Entry.bAlignToSlope)
	{
		const FVector Normal = WorldBuilderPlacementPrivate::GetGroundNormal(Terrain, Location);
		Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Normal) * Rotation;
	}
	return FTransform(Rotation, Location, FVector(Entry.bCanScale ? Object.Scale : 1.f));
}
