// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "CrewEscapeProxy.generated.h"

class ASquadUnit;
class UAnimSequence;
class USkeletalMeshComponent;

/**
 * @brief Looks like one crew member, without his weapon, and plays his escape from a wreck clip by clip while the real
 * soldier waits hidden. Has no tick: UVehicleCrewEscapeSubsystem sets the clip time and moves the actor along the
 * clip's root motion (the clip's root is locked in place on the mesh), so the timing holds off screen too.
 */
UCLASS(NotBlueprintable)
class RTS_SURVIVAL_API ACrewEscapeProxy : public AActor
{
	GENERATED_BODY()

public:
	ACrewEscapeProxy();

	/**
	 * @brief Spawns a look-alike of the soldier with his feet at a location, facing a yaw.
	 * @param SquadUnit The crew member to copy (body and the meshes on it, not his weapon).
	 * @param FeetLocation Where his feet are.
	 * @param FacingYaw World yaw he faces.
	 * @return The proxy, or null when the soldier has no skeletal mesh.
	 */
	static ACrewEscapeProxy* SpawnForSquadUnit(const ASquadUnit& SquadUnit, const FVector& FeetLocation, float FacingYaw);

	/**
	 * @brief Shows a clip, paused at its start; SetClipTime moves through it.
	 * @param Clip Clip on the soldier's skeleton, with root motion enabled.
	 * @param bLoop Loop the clip (fall loop); SetClipTime then wraps.
	 */
	void PlayClip(UAnimSequence* Clip, bool bLoop);

	void SetClipTime(float ClipTime);

	/** Evaluates the clip at its current time now, so the next rendered frame shows that pose. */
	void RefreshPose();

	/** @return Yaw of the body mesh relative to the actor: the soldier mesh's own offset, -90 for the infantry. */
	float GetMeshYawOffset() const { return M_MeshYawOffset; }

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> M_Root;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> M_BodyMesh;

	float M_MeshYawOffset = 0.f;
};
