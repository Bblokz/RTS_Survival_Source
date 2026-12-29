// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FPDGrabTarget;
struct FPDWormRig;

/** The way of a worm round a vehicle: from where it is, up over the side, once round the turret. In the space of the hull. */
struct RTS_SURVIVAL_API FPDWormCoil
{
	// Places of the middle of the body.
	TArray<FVector> Way;
	// The place on the roof that the head strikes at.
	FVector Roof = FVector::ZeroVector;

	/**
	 * @param Rig The worm.
	 * @param Target The vehicle.
	 * @param Head Where the head is now.
	 * @param Direction In which it goes.
	 * @return The way; empty when the vehicle has no shape.
	 */
	static FPDWormCoil Make(const FPDWormRig& Rig, const FPDGrabTarget& Target, const FVector& Head, const FVector& Direction);

	/** @return Height at which a body of this radius rests here, on the vehicle or on the ground beside it. */
	static double GetRestHeight(const FPDGrabTarget& Target, const FVector& Place, double Radius);
};
