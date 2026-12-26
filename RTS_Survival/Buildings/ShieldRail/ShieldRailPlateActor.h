// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailPlateMesh.h"
#include "ShieldRailTypes.h"

#include "ShieldRailPlateActor.generated.h"

class FShieldRailNetwork;
class UProceduralMeshComponent;
class UShieldRailPieceSet;

/** @brief One platform as it is shown now. */
USTRUCT()
struct FShieldRailPlateView
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Mesh = nullptr;

	FVector2D HalfExtent = FVector2D::ZeroVector;
	FShieldRailPlateShape Shape;
};

/**
 * @brief Shows the platforms of a Shield base: concrete with striped kerbs. Give it the regions after every change; it only
 * makes the platforms again that look different. They have no collision and do not affect navigation, as the plateaus of
 * the other Soviet buildings.
 * @note M_PieceSet: set in blueprint, for the materials.
 */
UCLASS()
class RTS_SURVIVAL_API AShieldRailPlateActor : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailPlateActor();

	/** Set the materials before the first platform is shown. */
	void SetPieceSet(UShieldRailPieceSet* PieceSet);

	/**
	 * @brief Shows these platforms and no others.
	 * @param Regions The platforms, in the world wherever the actor is.
	 * @param Network The track, for the gaps in the kerbs.
	 * @param Terrain Gives the height of each platform's top.
	 */
	void ShowPlates(
		const TArray<FShieldRailRegion>& Regions, const FShieldRailNetwork& Network, const FShieldRailTerrain& Terrain);

private:
	UPROPERTY(VisibleAnywhere, Category = "Shield Rail", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> M_Root;

	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UShieldRailPieceSet> M_PieceSet;

	// By region id.
	UPROPERTY(Transient)
	TMap<int32, FShieldRailPlateView> M_Views;

	void RemoveOldPlates(const TArray<FShieldRailRegion>& Regions);
	void AddMeshComponent(FShieldRailPlateView& View);
	void FillMesh(const FShieldRailRegion& Region, const FShieldRailPlateView& View) const;
};
