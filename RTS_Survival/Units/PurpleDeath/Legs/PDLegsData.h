// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"
#include "PDLegsTuning.h"
#include "PDLegsData.generated.h"

class USkeletalMesh;

/**
 * @brief Lives on the skeletal mesh of a legged Purple Death creature and changes how it walks. A mesh without it
 * walks with the default values.
 */
UCLASS(BlueprintType, EditInlineNew)
class RTS_SURVIVAL_API UPDLegsData : public UAssetUserData
{
	GENERATED_BODY()

public:
	/** @return The tuning on the mesh, or the default values when it has none. */
	static FPDLegsTuning GetTuning(const USkeletalMesh* Mesh);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Legs", meta = (ShowOnlyInnerProperties))
	FPDLegsTuning Tuning;
};
