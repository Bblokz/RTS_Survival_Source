// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ShieldRailMarkers.generated.h"

class AShieldRailBase;
class UInstancedStaticMeshComponent;

/**
 * @brief The green signs on the ground where a Shield rail base can grow: the free sides of its plates and the open ends of its
 * track. Only those near the mouse show, so that a big base does not fill up with them.
 */
UCLASS(NotPlaceable, Transient)
class AShieldRailMarkers : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailMarkers();

	/** @brief Finds the places again when the base changed; cheap otherwise. */
	void UpdatePlaces(const AShieldRailBase& Base);
	void ShowNear(const FVector& Mouse);
	/** @return The nearest place within a reach. */
	TOptional<FVector> FindNear(const FVector2D& Point, double Reach) const;
	const TArray<FVector>& GetPlaces() const { return M_Places; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Rail base")
	TObjectPtr<UInstancedStaticMeshComponent> M_Signs;

	TArray<FVector> M_Places;
	TArray<int32> M_ShownPlaces;
	int32 M_Revision = INDEX_NONE;

	void AddPlateSides(const AShieldRailBase& Base);
	void AddOpenEnds(const AShieldRailBase& Base);
};
