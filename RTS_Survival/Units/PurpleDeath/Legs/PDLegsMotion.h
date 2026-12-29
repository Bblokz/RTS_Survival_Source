// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** How the creature as a whole moves through the world. */
struct RTS_SURVIVAL_API FPDCreatureMotion
{
	FVector Location = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	double Scale = 1.0;
	FVector Velocity = FVector::ZeroVector;
	FVector Acceleration = FVector::ZeroVector;
	// Radians per second, positive to the right.
	double YawRate = 0.0;
	// Part of the last movement up or down that was a step (a kerb) and no steady climb, in cm.
	double VerticalStep = 0.0;

	void Restart(const FTransform& Component);
	void Update(const FTransform& Component, double Seconds);

	/** @return World place that a point of the creature will have after this time if it keeps moving as it does. */
	FVector Predict(const FVector& LocalPoint, double SecondsAhead) const;
	FVector ToWorld(const FVector& LocalPoint) const { return Location + Rotation.RotateVector(LocalPoint * Scale); }
	FVector ToLocal(const FVector& WorldPoint) const { return Rotation.UnrotateVector(WorldPoint - Location) / Scale; }
	FVector DirectionToLocal(const FVector& WorldDirection) const { return Rotation.UnrotateVector(WorldDirection); }
};
