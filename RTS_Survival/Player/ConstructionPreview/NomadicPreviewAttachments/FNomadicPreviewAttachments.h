#pragma once

#include "CoreMinimal.h"

#include "FNomadicPreviewAttachments.generated.h"

class ANomadicVehicle;
struct FUnloadBaySettings;
class UStaticMesh;

/** An area where harvesters unload, in the preview pivot's frame (the truck root the building mesh is offset from). */
struct FNomadicPreviewDropOffArea
{
	FVector2D Center = FVector2D::ZeroVector;
	// Yaw of the area's X side in degrees; for an unload bay X runs along the docked harvester's hull.
	float Yaw = 0.f;
	FVector2D Size = FVector2D::ZeroVector;
};

/** Where trained units leave the building, in the preview pivot's frame. */
struct FNomadicPreviewTrainingExit
{
	bool bIsSet = false;
	// The trainer's spawn socket.
	FVector2D SpawnPoint = FVector2D::ZeroVector;
	// Arrow tail: on the spawn point, or where the exit leaves the mesh bounds when the spawn point is inside them
	// (the hologram is opaque, an arrow inside the building would be hidden).
	FVector2D ArrowTail = FVector2D::ZeroVector;
	// Unit length; from the spawn socket towards the rally point socket.
	FVector2D Direction = FVector2D(1.f, 0.f);
};

USTRUCT()
struct FNomadicPreviewAttachments
{
	GENERATED_BODY()

	// If the nomadic vehicle has build radius after placement the radius is non zero.
	float BuildingRadius = 0.f;

	FVector AttachmentOffset = FVector::ZeroVector;

	// One per unload bay of the building's crane, or the drop-off socket when it has no crane. Empty: no drop-off.
	TArray<FNomadicPreviewDropOffArea> DropOffAreas;

	FNomadicPreviewTrainingExit TrainingExit;

	/**
	 * @brief Reads where harvesters unload and where trained units leave from the building mesh asset and the unload
	 * station's defaults: while the preview runs the vehicle is still a truck, so its building mesh component and
	 * station do not exist yet.
	 * @param Nomadic The truck the preview is for.
	 * @param OutAttachments Receives DropOffAreas and TrainingExit.
	 */
	static void AddBuildingMarkers(const ANomadicVehicle& Nomadic, FNomadicPreviewAttachments& OutAttachments);

	static FNomadicPreviewDropOffArea GetBayArea(const FUnloadBaySettings& Bay);

private:
	static void AddDropOffAreas(const ANomadicVehicle& Nomadic, const UStaticMesh& BuildingMesh,
	                            FNomadicPreviewAttachments& OutAttachments);

	static void SetTrainingExit(const ANomadicVehicle& Nomadic, const UStaticMesh& BuildingMesh,
	                            FNomadicPreviewAttachments& OutAttachments);

	/** @brief Moves the markers from the building mesh's frame into the preview pivot's (the truck root's) frame. */
	static void ShiftByBuildingMeshOffset(const ANomadicVehicle& Nomadic, FNomadicPreviewAttachments& OutAttachments);
};
