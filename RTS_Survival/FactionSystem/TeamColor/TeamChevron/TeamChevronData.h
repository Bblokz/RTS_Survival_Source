// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TeamChevronData.generated.h"

/**
 * @brief Where the team colour chevrons sit on one mesh, in the mesh's own cm (X forward). Hull and turret share their
 * material on most Soviet vehicles, so the place belongs to the mesh and not to the material.
 * An arm of 0 cm means that this mesh has no chevron of that kind.
 */
USTRUCT(BlueprintType)
struct FTeamChevronPlacement
{
	GENERATED_BODY()

	// X of the point of the front and the rear hull chevron; the same value twice gives one chevron.
	UPROPERTY(EditAnywhere, Category = "Hull")
	float HullFrontTipX = 0.f;

	UPROPERTY(EditAnywhere, Category = "Hull")
	float HullRearTipX = 0.f;

	// Thickness of the arms along X.
	UPROPERTY(EditAnywhere, Category = "Hull")
	float HullArm = 0.f;

	// Nothing below this height is painted, so wheels and tracks stay clean.
	UPROPERTY(EditAnywhere, Category = "Hull")
	float HullMinZ = 0.f;

	UPROPERTY(EditAnywhere, Category = "Turret")
	float TurretTipX = 0.f;

	UPROPERTY(EditAnywhere, Category = "Turret")
	float TurretArm = 0.f;

	// Roof height: below it the arms run on down the walls, raked back.
	UPROPERTY(EditAnywhere, Category = "Turret")
	float TurretTopZ = 0.f;

	// Middle line of the mesh, where the points sit.
	UPROPERTY(EditAnywhere, Category = "Shared")
	float CentreY = 0.f;

	// On a mesh that is hull and turret or cab in one: the box that holds the turret or cab. The turret chevron is only
	// painted inside it and the hull chevrons only outside it. BoxMaxX = BoxMinX means no box.
	UPROPERTY(EditAnywhere, Category = "Box")
	float BoxMinX = 0.f;

	UPROPERTY(EditAnywhere, Category = "Box")
	float BoxMaxX = 0.f;

	UPROPERTY(EditAnywhere, Category = "Box")
	float BoxMinZ = 0.f;

	UPROPERTY(EditAnywhere, Category = "Box")
	float BoxHalfWidth = 0.f;
};

/**
 * @brief Chevron placement per mesh, read once per game by FTeamChevronPlacements and named in Project Settings > Game >
 * Team Chevron. Written by Source/Tools/SovietVehicleTeamColor/ue_chevron.py, not by hand.
 */
UCLASS(BlueprintType)
class UTeamChevronData : public UDataAsset
{
	GENERATED_BODY()

public:
	const TMap<TSoftObjectPtr<UObject>, FTeamChevronPlacement>& GetPlacementPerMesh() const { return M_PlacementPerMesh; }

private:
	// Static or skeletal mesh.
	UPROPERTY(EditAnywhere, Category = "Team Chevron", meta = (AllowPrivateAccess = "true"))
	TMap<TSoftObjectPtr<UObject>, FTeamChevronPlacement> M_PlacementPerMesh;
};
