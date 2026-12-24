// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "WorldBuilderDoodadActors.generated.h"

class UDecalComponent;
class UNavModifierComponent;
class UStaticMeshComponent;
struct FWorldBuilderDoodadLook;

/**
 * @brief A mesh of a custom map that only looks nice. Call Init right after the spawn, before the navmesh is built.
 * Shots go through it; units and buildings go around it when its look says so.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class AWorldBuilderDoodadMesh : public AActor
{
	GENERATED_BODY()

public:
	AWorldBuilderDoodadMesh();

	void Init(const FWorldBuilderDoodadLook& Look);

private:
	void BlockUnits();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Mesh = nullptr;

	// Cuts the shapes of the mesh's simple collision out of the navmesh; only registered for meshes that block.
	UPROPERTY()
	TObjectPtr<UNavModifierComponent> M_NavBlocker = nullptr;
};

/** @brief A decal on the ground of a custom map. Call Init right after the spawn. */
UCLASS(NotBlueprintable, NotPlaceable)
class AWorldBuilderDoodadDecal : public AActor
{
	GENERATED_BODY()

public:
	AWorldBuilderDoodadDecal();

	void Init(const FWorldBuilderDoodadLook& Look, int32 ObjectKey);

private:
	UPROPERTY()
	TObjectPtr<UDecalComponent> M_Decal = nullptr;
};
