// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class ASquadUnit;
class USkeletalMeshComponent;

/**
 * @brief Dresses a look-alike of a soldier: copies his body mesh, materials and the meshes hanging on it onto another
 * actor's skeletal mesh. Used by actors that stand in for a soldier during a scripted move (parachute jumpers,
 * crews bailing out of wrecks) while the real soldier waits hidden.
 */
namespace FSoldierLookCopy
{
	/**
	 * @brief Copies the body: skeletal mesh asset, scale and materials.
	 * @param TargetBody The look-alike's skeletal mesh.
	 * @param SourceMesh The soldier's skeletal mesh.
	 */
	RTS_SURVIVAL_API void CopyBody(USkeletalMeshComponent& TargetBody, const USkeletalMeshComponent& SourceMesh);

	/**
	 * @brief Copies every drawn mesh hanging on the soldier's skeletal mesh (helmet, kit, ...) onto the look-alike,
	 * on the same sockets, so they follow its pose.
	 * @param TargetOwner Actor that owns the copies.
	 * @param TargetBody The look-alike's skeletal mesh the copies attach to.
	 * @param SquadUnit The soldier to copy.
	 * @param bIncludeAttachedActors True also copies attached actors (the weapon, a child actor on a hand socket).
	 */
	RTS_SURVIVAL_API void CopyAttachedMeshes(AActor& TargetOwner, USkeletalMeshComponent& TargetBody,
	                                         const ASquadUnit& SquadUnit, bool bIncludeAttachedActors);
}
