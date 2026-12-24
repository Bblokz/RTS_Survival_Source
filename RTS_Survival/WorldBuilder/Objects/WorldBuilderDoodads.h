// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class AActor;
class UDecalComponent;
struct FWorldBuilderCatalogEntry;
struct FWorldBuilderDoodadLook;

/** Meshes and decals without a Blueprint. The builder and the match both use this, so a map looks as it was built. */
namespace WorldBuilderDoodads
{
	/** @return How a decal component must stand on the placed object to lie on the ground. */
	FTransform GetDecalTransform(const FWorldBuilderDoodadLook& Look);
	/** @return The area of a decal around its place at scale 1; flat, because nothing stands there. */
	FBox GetDecalBounds(const FWorldBuilderDoodadLook& Look);
	/** @return Later objects lie on top; all of them lie under the craters and rings that a match draws. */
	int32 GetSortOrder(int32 ObjectKey);
	/** Everything but the transform and the sort order. Call it before the component is registered. */
	void SetupDecal(UDecalComponent& Decal, const FWorldBuilderDoodadLook& Look);

	/** @return The class that stands for a catalog entry in a match: its Blueprint, or the actor of a mesh or decal.
	 * Null when what it needs is not in this version of the game. */
	UClass* GetActorClass(const FWorldBuilderCatalogEntry& Entry);
	/** Gives an actor of GetActorClass its look; leaves Blueprints alone. Must happen before the navmesh is built. */
	void InitActor(AActor* Actor, const FWorldBuilderCatalogEntry& Entry, int32 ObjectKey);
}
