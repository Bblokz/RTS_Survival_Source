// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "Engine/EngineTypes.h"

class USkeletalMeshComponent;

/** Looks for the ground that a creature stands on: what its unit collides with, but no other units. */
class RTS_SURVIVAL_API FPDLegsGroundTrace
{
public:
	/** Reads what the unit of this mesh stops for. */
	void Read(const USkeletalMeshComponent& Mesh);

	/**
	 * @param World World to look in.
	 * @param Owner Unit that does not count.
	 * @param From Start of the ray.
	 * @param To Its end.
	 * @param OutGround Place on the ground.
	 * @return False when there is no ground, or it is too steep to stand on.
	 */
	bool Trace(const UWorld& World, const AActor* Owner, const FVector& From, const FVector& To, FVector& OutGround) const;

private:
	FCollisionResponseParams M_SolidResponses;
	ECollisionChannel M_SolidChannel = ECC_WorldStatic;
};
