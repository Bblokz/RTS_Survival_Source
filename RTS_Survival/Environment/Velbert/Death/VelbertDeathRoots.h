// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "VelbertDeathRoots.generated.h"

class FPurpleDeathField;
class UPurpleDeathGrowthSubsystem;
class UVelbertDeathTuning;

/**
 * @brief Black roots that claw out of the edge of one growth on Ger_Velbert, 1 to 3 m past the ground that hurts.
 * Only a picture: no collision, no harm, no shadow. Each stands in a cell of the edge and grows, burns and dries with it.
 */
UCLASS(NotBlueprintable, Transient)
class UVelbertDeathRoots : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UVelbertDeathRoots();

	/**
	 * @brief Takes its model and its place, still empty.
	 * @param Site Middle of the growth, on the ground.
	 * @param Kind Which model; each kind stands in cells of its own.
	 * @param Tuning Reach of the growth, and its colours.
	 * @return False without a model.
	 */
	bool Setup(const FVector& Site, int32 Kind, const UVelbertDeathTuning& Tuning);

	/** @brief Plants the cells of the real edge that the growth has got to. @param Growth Owner of the field. */
	void Plant(const UPurpleDeathGrowthSubsystem& Growth);

	/** @brief Wears the material that follows the field, and shows itself. @param Growth Owner of the materials. */
	void Wear(const UPurpleDeathGrowthSubsystem& Growth);

	/** @param Kind 0 to NumKinds - 1. @return Name of the model in the meshes of the growth. */
	static const TCHAR* GetModelName(int32 Kind);

	static constexpr int32 NumKinds = 2;
	// No tip lies further from the canister; the lane of the inspection column starts at 22.6 m.
	static constexpr float FurthestTipCm = 2250.f;

private:
	FVector M_Site = FVector::ZeroVector;
	float M_ReachCm = 0.f;
	float M_Glow = 0.f;
	float M_ShadeLight = 0.f;
	float M_Brightness = 0.f;
	int32 M_Kind = 0;
	uint32 M_SeenRevision = MAX_uint32;
	TSet<FIntPoint> M_Planted;

	/** @return Whether the living growth has got to this cell and no growth ever gets to the one outside it. */
	bool GetIsEdge(const FPurpleDeathField& Field, const FVector2D& Centre, float Time) const;
	void PlantCell(const FPurpleDeathField& Field, const FIntPoint& Cell, const FVector2D& Centre, float Height);
};
