// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

#include "WorldBuilderDoodadLook.generated.h"

class UMaterialInterface;
class UStaticMesh;

/**
 * @brief The look of a catalog entry without a Blueprint: one mesh, or one decal on the ground. Written by
 * Tools/WorldBuilder/wb_catalog_doodads.py; entries with a Blueprint leave it empty.
 */
USTRUCT(BlueprintType)
struct FWorldBuilderDoodadLook
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TSoftObjectPtr<UStaticMesh> Mesh;

	// Puts a mesh whose own pivot lies elsewhere in the middle of its place and on the ground.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FVector MeshOffsetCm = FVector::ZeroVector;

	// Units and buildings go around it. Its mesh needs simple collision.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	bool bBlocksUnits = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	TSoftObjectPtr<UMaterialInterface> DecalMaterial;

	// Width and height of the picture; its top points forward, along the yaw of the object.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FVector2D DecalSizeCm = FVector2D(400.0, 400.0);

	// How far above and below its place the decal still finds the ground.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	float DecalDepthCm = 100.f;

	// Some materials hold a sheet of pictures and read from this colour which one to show; white is neutral.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	FLinearColor DecalColor = FLinearColor::White;

	// For materials drawn for walls, which expect the decal to look out of the surface instead of into it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WorldBuilder")
	bool bDecalLooksOut = false;

	bool GetIsMesh() const { return not Mesh.IsNull(); }
	bool GetIsDecal() const { return not DecalMaterial.IsNull(); }
	bool GetIsSet() const { return GetIsMesh() || GetIsDecal(); }
};
