// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"
#include "TrackLinkPath.h"
#include "TrackSuspensionSolver.h"
#include "TrackRunningGearData.generated.h"

class AActor;
class UMaterialInterface;
class USkeletalMesh;

/**
 * @brief Lives on a chassis mesh and describes its wheels, springs and any track links. Vehicles using the mesh get
 * the suspension and pose for that layout when they spawn.
 * @note See the TrackFleet and WheelFleet guides in Source/Tools before changing a layout by hand.
 */
UCLASS(BlueprintType, EditInlineNew)
class RTS_SURVIVAL_API UTrackRunningGearData : public UAssetUserData
{
	GENERATED_BODY()

public:
	/** @return The running gear of the mesh, or null if no running gear data was attached. */
	static const UTrackRunningGearData* FindOn(const USkeletalMesh* Mesh);

	/** Installs the chassis mesh's running gear before the vehicle Blueprint reads its anim instance. */
	static void SetupVehicle(AActor& Vehicle);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	FTrackRunningGearLayout Layout;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	FTrackSuspensionTuning Tuning;

	// The links are laid out on the texture of this material. Leave empty when all vehicles with this mesh use track
	// materials with that same texture layout: each then keeps its own.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	TObjectPtr<UMaterialInterface> TrackMaterial;
};
