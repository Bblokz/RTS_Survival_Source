// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ShieldRailTypes.h"

#include "ShieldRailPieceSet.generated.h"

class UMaterialInterface;
class UStaticMesh;
enum class EShieldRailPlateSurface : uint8;

/**
 * @brief The meshes and materials of the rail track, one slot per piece of the track kit. Fill the slots in an asset and
 * set it on the track actor; a slot that is left empty shows a block of the piece's size.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UShieldRailPieceSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UShieldRailPieceSet();

	/** @return The mesh of a piece; null while its slot is empty. */
	UStaticMesh* GetMesh(EShieldRailPieceType PieceType) const;
	/** @return The material that shows a piece in a look other than built; null while it is not set. */
	UMaterialInterface* GetPreviewMaterial(EShieldRailPieceType PieceType, EShieldRailLook Look) const;
	/** @return The material of a surface of the platforms; null while it is not set. */
	UMaterialInterface* GetPlateMaterial(EShieldRailPlateSurface Surface) const;

	/** @return The space a piece takes around its origin, for the block that stands in for it. */
	static FBox GetPieceBounds(EShieldRailPieceType PieceType);

private:
	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail", meta = (AllowPrivateAccess = "true"))
	TMap<EShieldRailPieceType, TObjectPtr<UStaticMesh>> M_Meshes;

	// The preview materials are translucent and have to work on instances and on spline meshes. Bed is the ground the track
	// lies on, track is everything on top of it.
	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail|Preview", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_PlannedTrackMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail|Preview", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_PlannedBedMaterial;

	// Refused track, and the missing part of a cut stretch.
	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail|Preview", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_RefusedTrackMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail|Preview", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_RefusedBedMaterial;

	// The concrete that is under the other Soviet buildings, with textures that repeat, because a platform can have any size.
	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail|Platform", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_PlateTopMaterial;

	// The yellow and black stripes.
	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail|Platform", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_PlateKerbMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail|Platform", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_PlateSideMaterial;
};
