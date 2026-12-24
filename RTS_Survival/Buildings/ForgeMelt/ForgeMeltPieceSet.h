// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ForgeMeltTypes.h"

#include "ForgeMeltPieceSet.generated.h"

class UMaterialInterface;
class UStaticMesh;

/**
 * @brief The meshes and materials of the melt channels, one slot per piece of the kit. Fill the slots in an asset and set it on
 * the melt actor; a slot that is left empty shows a block of the piece's size.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UForgeMeltPieceSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UForgeMeltPieceSet();

	/** @return The mesh of a piece; null while its slot is empty. */
	UStaticMesh* GetMesh(EForgeMeltPieceType PieceType) const;
	/** @return The material that shows pieces in a look other than built; null while it is not set. */
	UMaterialInterface* GetPreviewMaterial(EForgeMeltLook Look) const;

	/** @return The space a piece takes around its origin, for the block that stands in for it. */
	static FBox GetPieceBounds(EForgeMeltPieceType PieceType);

private:
	UPROPERTY(EditDefaultsOnly, Category = "Forge Melt", meta = (AllowPrivateAccess = "true"))
	TMap<EForgeMeltPieceType, TObjectPtr<UStaticMesh>> M_Meshes;

	// The preview materials are translucent and have to work on instances and on spline meshes.
	UPROPERTY(EditDefaultsOnly, Category = "Forge Melt|Preview", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_PlannedMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Forge Melt|Preview", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> M_RefusedMaterial;
};
