// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegsGrabField.h"

struct FPDLeg;
struct FPDLegRig;

/** One part of a vehicle that is grabbed, and where it is in the space of the hull. */
struct FPDGrabPart
{
	TSharedPtr<const FPDGrabField> Field;
	FTransform Place = FTransform::Identity;
	bool bIsTurret = false;

	/** @return Height of its highest place in the space of the hull. */
	double GetHighest() const { return Place.GetLocation().Z + Field->GetHighest() * Place.GetScale3D().Z; }
};

/** A vehicle that is grabbed, in the space of its hull: X forward, Z up, in cm. */
struct RTS_SURVIVAL_API FPDGrabTarget
{
	// The hull comes first.
	TArray<FPDGrabPart> Parts;
	// Where the turret turns. Without a turret the creature sits on the middle of the hull.
	bool bHasTurret = false;
	FVector Axis = FVector::ZeroVector;
	// How far it has turned on the hull, in radians.
	double TurretYaw = 0.0;
	// The gun as a line, wherever it points at this moment.
	bool bHasGun = false;
	FVector GunFrom = FVector::ZeroVector;
	FVector GunTo = FVector::ZeroVector;
	double GroundHeight = 0.0;

	bool GetIsValid() const { return not Parts.IsEmpty() && Parts[0].Field && Parts[0].Field->GetIsValid(); }
	/**
	 * @param Place Seen from above.
	 * @param bOutIsTurret Whether the highest surface there belongs to a turret.
	 * @return Height of the vehicle at this place, or FPDGrabField::Nothing.
	 */
	double GetHeight(const FVector& Place, bool& bOutIsTurret) const;
};

/** A place where one claw can hold on, in the space of the hull. */
struct FPDGrabHold
{
	FVector Claw = FVector::ZeroVector;
	// Beside the hull, from where the claw closes round the edge.
	FVector Approach = FVector::ZeroVector;
	// Direction of the leg seen from above.
	FVector Outward = FVector::ForwardVector;
	// Lower is better.
	double Cost = 0.0;
	// It goes round an edge; otherwise the claw stands on a surface.
	bool bIsHooked = false;
};

/** Where a creature sits on a vehicle, and the places that every leg can hold on to, worked out from its real shape. */
struct RTS_SURVIVAL_API FPDGrabPlan
{
	// A creature that stands here has the tip of its sting on the roof. In the space of the hull.
	FTransform Seat = FTransform::Identity;
	// For each leg of the rig, best first.
	TArray<TArray<FPDGrabHold>> Holds;

	/**
	 * @param Rig The creature that jumps on.
	 * @param Target The vehicle.
	 * @param Heading Direction in which the creature looks, in the space of the hull. It turns as little as possible.
	 */
	static FPDGrabPlan Make(const FPDLegRig& Rig, const FPDGrabTarget& Target, const FVector& Heading);

	/** @return False when too many claws find nothing to hold on to. */
	bool GetIsPossible() const;
};
