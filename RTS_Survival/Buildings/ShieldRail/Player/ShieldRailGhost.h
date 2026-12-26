// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ShieldRailGhost.generated.h"

class UMaterialInterface;
class UStaticMeshComponent;

/** @brief The see-through building that stands on a planned plate: the static meshes of a building, without its logic. */
UCLASS(NotPlaceable, Transient)
class AShieldRailGhost : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailGhost();

	/**
	 * @brief Takes over the look of a building.
	 * @param BuildingClass Null shows nothing, as for a plate by itself.
	 * @param Material For every mesh; null keeps their own.
	 */
	void ShowClass(UClass* BuildingClass, UMaterialInterface* Material);
	/** @brief Changes the look of every mesh; null changes nothing. */
	void SetMaterial(UMaterialInterface* Material);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> M_Meshes;

	void AddMesh(const UStaticMeshComponent& Template, const FTransform& Transform, UMaterialInterface* Material);
};
