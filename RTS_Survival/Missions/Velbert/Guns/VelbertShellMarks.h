// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "VelbertShellMarks.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;

/** The narrow bands of ground a target ring is drawn on; places are measured from the middle of the ring. */
struct FVelbertRingMesh
{
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	// Place from the middle in radii, so the material draws exact circles however coarse the mesh is.
	TArray<FVector2D> UVs;
	// Red = on a rock face or at its edge. Alpha = less where a band runs along a face and would become a wide sheet.
	TArray<FColor> Colours;
};

/** @brief Shape and clock of the target ring, without a world. */
namespace VelbertShellRing
{
	/** @param GroundHeight Height of the ground at a place, both measured from the middle of the ring. */
	FVelbertRingMesh BuildMesh(double RadiusCm, TFunctionRef<double(const FVector2D&)> GroundHeight);

	/** @return How much of the ring is lit: 0 when the guns take aim, 1 when the first shell lands. */
	float GetLitShare(float SecondsLeft, float SecondsInAll);
}

/**
 * @brief The ring on the ground where a salvo comes down. Lies in the world, not on the HUD; units and buildings cover it.
 * Its dashes light up clockwise from the north until the first shell lands. The owner lays it, sets the clock and destroys it.
 * @note A mesh on measured heights and no decal: a decal is painted onto the units and buildings that stand in it.
 */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AVelbertShellMark : public AActor
{
	GENERATED_BODY()

public:
	AVelbertShellMark();

	/** @brief Makes a ring and lays it on the ground. @return Null when the world refuses the actor. */
	static AVelbertShellMark* Lay(UWorld& World, UMaterialInterface& Material, const FVector& Centre, double RadiusCm);

	/** @return The material of the ring, or null (reported). */
	static UMaterialInterface* LoadMaterial(const TSoftObjectPtr<UMaterialInterface>& Ring);

	/** @return The ground under or over the place, rock walls and ramps too; the place itself where there is none. */
	static FVector FindGround(const UWorld& World, const FVector& Place);

	/** @param LitShare 0-1, see VelbertShellRing::GetLitShare. */
	void SetClock(float LitShare);

private:
	void Show(const UWorld& World, UMaterialInterface& Material, double RadiusCm);

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> M_Ring = nullptr;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_Look = nullptr;
};
