// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPlacement.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderAircraft.h"

namespace WorldBuilderPlacementPrivate
{
	constexpr double SlopeSampleCm = 150.0;

	/** @return How far from the middle the slope is measured: a large decal lies on the whole hillside, not on one bump. */
	double GetSlopeSampleCm(const FWorldBuilderCatalogEntry& Entry, const float Scale)
	{
		const double HalfSize = Entry.Doodad.GetIsDecal() ? Entry.Doodad.DecalSizeCm.GetMin() * 0.5 * Scale : 0.0;
		return FMath::Max(SlopeSampleCm, HalfSize);
	}

	FVector GetGroundNormal(const UWorldBuilderTerrain& Terrain, const FVector& Location, const double SampleCm)
	{
		const FVector North(SampleCm, 0.0, 0.0);
		const FVector East(0.0, SampleCm, 0.0);
		const double RiseX = Terrain.GetGroundZ(Location + North) - Terrain.GetGroundZ(Location - North);
		const double RiseY = Terrain.GetGroundZ(Location + East) - Terrain.GetGroundZ(Location - East);
		return FVector(-RiseX, -RiseY, 2.0 * SampleCm).GetSafeNormal();
	}

	double GetAircraftHeightCm(const FWorldBuilderCatalogEntry& Entry, const FWorldBuilderObject& Object)
	{
		// The builder and the match have loaded the class before they place anything of it.
		const UClass* const ActorClass = Entry.GetIsAircraft() ? Entry.ActorClass.Get() : nullptr;
		return ActorClass ? WorldBuilderAircraft::GetHeightCm(*ActorClass, Object.bIsAirborne) : 0.0;
	}
}

double WorldBuilderPlacement::GetSlopeReachCm(const FWorldBuilderCatalogEntry& Entry, const FWorldBuilderObject& Object)
{
	return Entry.bAlignToSlope ? WorldBuilderPlacementPrivate::GetSlopeSampleCm(Entry, Entry.bCanScale ? Object.Scale : 1.f) : 0.0;
}

FTransform WorldBuilderPlacement::GetObjectTransform(const UWorldBuilderTerrain& Terrain,
                                                     const FWorldBuilderCatalogEntry& Entry,
                                                     const FWorldBuilderObject& Object)
{
	FVector Location(Object.Position, 0.0);
	Location.Z = Terrain.GetGroundZ(Location) + Object.LiftCm + WorldBuilderPlacementPrivate::GetAircraftHeightCm(Entry, Object);
	const float Scale = Entry.bCanScale ? Object.Scale : 1.f;
	const bool bHasShape = Entry.GetCanShape();
	FQuat Rotation = (bHasShape ? Object.GetRotation() : FRotator(0.0, Object.Yaw, 0.0)).Quaternion();
	if (Entry.bAlignToSlope)
	{
		const double SampleCm = WorldBuilderPlacementPrivate::GetSlopeSampleCm(Entry, Scale);
		const FVector Normal = WorldBuilderPlacementPrivate::GetGroundNormal(Terrain, Location, SampleCm);
		Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Normal) * Rotation;
	}
	return FTransform(Rotation, Location, bHasShape ? Object.GetFullScale() : FVector(Scale));
}
