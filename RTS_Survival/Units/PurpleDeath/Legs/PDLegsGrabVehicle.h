// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegsGrabPlan.h"

class AActor;
class ACPPTurretsMaster;
class UPrimitiveComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/** Reads a vehicle for a creature that grabs it: which meshes it is made of, and where they and its gun are now. */
class RTS_SURVIVAL_API FPDGrabVehicle
{
public:
	/**
	 * @brief Finds the hull and the turret. Everything that a shell can hit counts.
	 * @param Vehicle The actor that is grabbed.
	 * @return False when it has no hull to hold on to.
	 */
	bool Read(const AActor& Vehicle);
	/** @return False when the vehicle is gone. */
	bool Update();

	/** @return The mesh of the hull first, then those of the first turret that shells can hit. Empty without a hull. */
	static TArray<const UStaticMeshComponent*> FindParts(const AActor& Vehicle);

	const FPDGrabTarget& GetTarget() const { return M_Target; }
	const FTransform& GetHull() const { return M_Place; }

private:
	TWeakObjectPtr<const AActor> M_Vehicle;
	// In the order of the parts of the target; the hull comes first.
	TArray<TWeakObjectPtr<const UStaticMeshComponent>> M_Parts;
	TWeakObjectPtr<const USkeletalMeshComponent> M_Gun;
	TWeakObjectPtr<const USceneComponent> M_Turret;
	FName M_Muzzle = NAME_None;
	FPDGrabTarget M_Target;
	FTransform M_Place = FTransform::Identity;

	/** @return The parts of one actor that shells hit, the largest first. */
	static TArray<const UStaticMeshComponent*> GetSolidParts(const AActor& Actor);
	static TArray<const ACPPTurretsMaster*> GetTurrets(const AActor& Vehicle);
	bool AddPart(const UStaticMeshComponent& Part, bool bIsTurret);
	void ReadGun(const ACPPTurretsMaster& Turret);
};
