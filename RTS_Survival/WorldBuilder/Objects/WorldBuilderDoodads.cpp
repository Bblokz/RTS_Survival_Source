// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderDoodads.h"

#include "Components/DecalComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderDoodadActors.h"

namespace WorldBuilderDoodadsPrivate
{
	// Decals of a match start at 0. Keys of objects in a map file stay below this number.
	constexpr int32 LowestSortOrder = -100000001;
	constexpr int32 HighestSortOrder = -1;
	constexpr double HalfThicknessCm = 5.0;
}

FTransform WorldBuilderDoodads::GetDecalTransform(const FWorldBuilderDoodadLook& Look)
{
	// A decal looks along its X axis, and its picture has the right side along Z and the bottom along Y. Both turns
	// put the top of the picture forward; the second one is for pictures that are drawn upside down for walls.
	const FRotator IntoGround(-90.0, 90.0, 0.0);
	const FRotator OutOfGround(90.0, -90.0, 0.0);
	return FTransform(Look.bDecalLooksOut ? OutOfGround : IntoGround);
}

FBox WorldBuilderDoodads::GetDecalBounds(const FWorldBuilderDoodadLook& Look)
{
	const FVector Extent(Look.DecalSizeCm.Y * 0.5, Look.DecalSizeCm.X * 0.5, WorldBuilderDoodadsPrivate::HalfThicknessCm);
	return FBox(-Extent, Extent);
}

int32 WorldBuilderDoodads::GetSortOrder(const int32 ObjectKey)
{
	using namespace WorldBuilderDoodadsPrivate;
	// The object under the cursor has a negative key and lies on top.
	return ObjectKey < 0 ? HighestSortOrder : FMath::Min(LowestSortOrder + ObjectKey, HighestSortOrder);
}

void WorldBuilderDoodads::SetupDecal(UDecalComponent& Decal, const FWorldBuilderDoodadLook& Look)
{
	Decal.SetDecalMaterial(Look.DecalMaterial.LoadSynchronous());
	Decal.DecalSize = FVector(Look.DecalDepthCm, Look.DecalSizeCm.Y * 0.5, Look.DecalSizeCm.X * 0.5);
	Decal.SetDecalColor(Look.DecalColor);
	// Otherwise small decals vanish at the camera height of the game.
	constexpr float NeverFades = 0.f;
	Decal.SetFadeScreenSize(NeverFades);
}

UClass* WorldBuilderDoodads::GetActorClass(const FWorldBuilderCatalogEntry& Entry)
{
	if (Entry.Doodad.GetIsMesh())
	{
		return IsValid(Entry.Doodad.Mesh.LoadSynchronous()) ? AWorldBuilderDoodadMesh::StaticClass() : nullptr;
	}
	if (Entry.Doodad.GetIsDecal())
	{
		return IsValid(Entry.Doodad.DecalMaterial.LoadSynchronous()) ? AWorldBuilderDoodadDecal::StaticClass() : nullptr;
	}
	return Entry.ActorClass.LoadSynchronous();
}

void WorldBuilderDoodads::InitActor(AActor* const Actor, const FWorldBuilderCatalogEntry& Entry, const int32 ObjectKey)
{
	if (AWorldBuilderDoodadMesh* const Mesh = Cast<AWorldBuilderDoodadMesh>(Actor))
	{
		Mesh->Init(Entry.Doodad);
	}
	else if (AWorldBuilderDoodadDecal* const Decal = Cast<AWorldBuilderDoodadDecal>(Actor))
	{
		Decal->Init(Entry.Doodad, ObjectKey);
	}
}
