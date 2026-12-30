// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDLandingMark.generated.h"

class AProjectile;
class UMaterialInterface;
class UStaticMeshComponent;
class UWorld;

/** Where and when something thrown in an arc comes down. */
struct FPDLanding
{
	FVector Place = FVector::ZeroVector;
	float Seconds = 0.f;
};

/**
 * @brief A circle on the ground where a pod will come down, gone when it is there. Only for the eye: every machine lays its
 * own when it sees the pod leave.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class RTS_SURVIVAL_API APDLandingMark : public AActor
{
	GENERATED_BODY()

public:
	APDLandingMark();

	/**
	 * @brief Lays a mark for a projectile that has just left.
	 * @param Projectile In flight, thrown in an arc.
	 * @param RadiusCm What its burst reaches.
	 * @param Material A target area material; without one there is no mark.
	 * @return The mark, or null when the projectile meets no ground.
	 */
	static APDLandingMark* MarkLandingOf(const AProjectile& Projectile, float RadiusCm, UMaterialInterface* Material);

	/** @brief As MarkLandingOf, for something whose landing place and time are known. No material, no mark. */
	static APDLandingMark* MarkPlace(UWorld& World, const FVector& Place, float RadiusCm, float Seconds,
	                                 UMaterialInterface* Material);

	/** @return Where the projectile meets the ground on its way. */
	static TOptional<FPDLanding> FindLanding(const AProjectile& Projectile);

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Plane;

	void Show(float RadiusCm, UMaterialInterface& Material);
};
