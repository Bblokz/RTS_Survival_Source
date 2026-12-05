// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintGeometry.h"

class ANomadicVehicle;
class UStaticMeshComponent;

/**
 * @brief Keeps a nomadic building's vehicle footprint (URTSVehicleNavFootprintComponent) in step with its building
 * mesh: on while the mesh is solid (deploy animation, building, pack-up), off as a truck. Leaves plain open ground from
 * the trainer's spawn socket to its rally point, at the harvester drop-off, at the unload crane's overflow point and in
 * every unload bay (from the docked hull out past the approach point).
 */
namespace FNomadicVehicleNavFootprint
{
	void SetFootprintEnabled(ANomadicVehicle& Nomadic, bool bEnable);

	/** @return The lanes the building keeps open for vehicles; socket expansions on it keep them open too. */
	TArray<FRTSNavKeepClearLane> BuildKeepClearLanes(ANomadicVehicle& Nomadic);

	/**
	 * @brief A lane from a point inside the building to just outside its nearest side.
	 * @param BuildingMesh Mesh whose local bounds give the sides.
	 * @param Point World location to keep reachable.
	 * @return The lane; invalid when the mesh has no bounds.
	 */
	FRTSNavKeepClearLane MakeLaneToNearestSide(const UStaticMeshComponent& BuildingMesh, const FVector& Point);

	/**
	 * @param BuildingMesh The nomadic building's mesh.
	 * @return The frame the unload crane's bays are authored in: the mesh's location and rotation, without its scale.
	 */
	FTransform GetUnloadStationTransform(const UStaticMeshComponent& BuildingMesh);
}
