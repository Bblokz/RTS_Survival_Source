// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "VelbertRepairLamps.generated.h"

class FVelbertRules;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;

/** Plain triangles in the frame of the row: x away from the mill, y along its wall, z up from the ground. */
struct FVelbertLampMesh
{
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
};

/** @brief How many lamps are lit, where the row stands and what it looks like, without a world. */
namespace VelbertRepairLamps
{
	constexpr int32 LampCount = 9;

	/** @return Lamps filled for the next tank; 0 while nobody works, when it is over, and at a dark or destroyed mill. */
	RTS_SURVIVAL_API int32 CountLit(const FVelbertRules& Rules, int32 Mill);

	/**
	 * @brief The mills are long houses side by side, so the yard lies along a long wall and not at a gable.
	 * @param House Box of the mill in its own frame.
	 * @param Yard Any place in the yard, in the same frame.
	 * @param AsideCm From the middle of the wall to the right, as seen from the yard.
	 * @return The middle of the row, at the height of the bottom of the box.
	 */
	RTS_SURVIVAL_API FTransform MakePlace(const FBox& House, const FVector& Yard, double AsideCm);

	/** @return The lamps First to End - 1; 0 is the left one as seen from the yard. */
	RTS_SURVIVAL_API FVelbertLampMesh BuildLamps(int32 First, int32 End);
	/** @return The two posts and the rail under the lamps. */
	RTS_SURVIVAL_API FVelbertLampMesh BuildStand();
}

/**
 * @brief The row of nine lamps at the yard side of one mill: how far the workshop is with the next tank. Lies in the world,
 * not on the HUD. The owner places it and tells it how many are lit; it keeps no time and blocks nothing.
 */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AVelbertRepairLamps : public AActor
{
	GENERATED_BODY()

public:
	AVelbertRepairLamps();

	/**
	 * @param Yard Any place in the yard.
	 * @param Material Needs a vector parameter "Color". Without one only the lit lamps are drawn, in the default look.
	 * @return Null when the actor has no mesh that could be the house.
	 */
	static AVelbertRepairLamps* PlaceAt(const AActor& Mill, const FVector& Yard, double AsideCm, UMaterialInterface* Material);

	/** @brief Shows this many at once, whatever was shown before. */
	void Show(int32 LitLamps);

private:
	void Build(UMaterialInterface* Material);
	void SetSection(int32 Section, const FVelbertLampMesh& Mesh) const;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> M_Row = nullptr;

	int32 M_LitLamps = INDEX_NONE;
	// Without its material a dark lamp looks like a lit one, so it is left out.
	bool bM_HasMaterial = false;
};
