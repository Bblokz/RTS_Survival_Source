// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PDLegsGrabField.h"
#include "PDLegsGrabShapes.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * @brief The visible shapes of hulls and turrets, so that a creature can hook its claws round them. They are measured in
 * the editor, because a packaged game no longer knows the triangles of a mesh.
 * A vehicle that is missing here is felt by its collision, which is often narrower than its fenders.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UPDGrabShapes : public UDataAsset
{
	GENERATED_BODY()

public:
	/**
	 * @brief Measures a mesh and keeps its shape. Works in the editor only.
	 * @param Mesh Hull or turret with its real outline.
	 * @return False when the mesh has nothing to hold on to.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	bool AddMesh(UStaticMesh* Mesh);

	/**
	 * @brief Measures the hull and the turret of a vehicle that stands in a world. Works in the editor only.
	 * @param Vehicle Vehicle that creatures can grab.
	 * @return How many shapes are new.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	int32 AddVehicle(const AActor* Vehicle);

	UFUNCTION(BlueprintPure, Category = "Purple Death|Legs")
	int32 GetNumShapes() const { return M_Shapes.Num(); }

	/** @return Shape of the mesh of this part in the space of the mesh, or nothing. */
	static TSharedPtr<const FPDGrabField> GetShape(const UStaticMeshComponent& Part);

private:
	UPROPERTY()
	TMap<TSoftObjectPtr<UStaticMesh>, FPDGrabField> M_Shapes;

	static UPDGrabShapes* LoadShapes();
	/** Feels a part from above with rays. */
	static TSharedPtr<const FPDGrabField> FeelCollision(const UStaticMeshComponent& Part);
};
