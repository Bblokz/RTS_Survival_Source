// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** The wreck as a box in the frame of its actor (scale included), measured when the fall starts. */
struct FWreckAirFallBody
{
	FVector LocalCentre = FVector::ZeroVector;
	FVector Extent = FVector::ZeroVector;
};

/** Ground right below the centre of the wreck. */
struct FWreckAirFallGround
{
	FVector Point = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
};

/** Where the falling wreck is and how it moves; Centre is the world location of the centre of its box. */
struct FWreckAirFallState
{
	FVector Centre = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	FVector Velocity = FVector::ZeroVector;
	// World axis scaled by degrees per second.
	FVector TumbleDegrees = FVector::ZeroVector;
	float ElapsedSeconds = 0.f;
};

/**
 * @brief The fall of a wreck whose tank died hanging under an aircraft, kept free of actors so the automation tests
 * (RTS.Wreck.AirFall) can check it; UWreckAirFallComponent moves the wreck with it.
 */
namespace FWreckAirFallMath
{
	/** @return Distance from the centre of the box to its furthest corner along Direction (a unit vector). */
	RTS_SURVIVAL_API float GetReach(const FVector& Extent, const FQuat& Rotation, const FVector& Direction);

	/** @return Seconds until something at Height above the ground lands; 0 at or below the ground. */
	RTS_SURVIVAL_API float GetFallSeconds(float Height, float VelocityZ, float GravityZ);

	/** @return Tumble speed (deg/s) that tilts the wreck no further than MaxTiltDegrees during the whole fall. */
	RTS_SURVIVAL_API float LimitTumbleSpeed(float WantedDegrees, float FallSeconds, float MaxTiltDegrees);

	/** @brief Moves the wreck on by one step; exact for constant gravity, so the step length does not matter. */
	RTS_SURVIVAL_API void StepFall(FWreckAirFallState& State, float DeltaSeconds, float GravityZ);

	/** @return Whether the lowest corner of the box is on or below the ground plane. */
	RTS_SURVIVAL_API bool GetIsTouchingGround(const FWreckAirFallState& State, const FVector& Extent,
	                                          const FWreckAirFallGround& Ground);

	/** @brief Puts the lowest corner SinkCm into the ground plane; only the height of the wreck changes. */
	RTS_SURVIVAL_API void PlaceOnGround(FWreckAirFallState& State, const FVector& Extent,
	                                    const FWreckAirFallGround& Ground, float SinkCm);

	/** @return Rotation of the wreck lying upright on the ground plane, with the heading it has now. */
	RTS_SURVIVAL_API FQuat GetRestRotation(const FQuat& Rotation, const FVector& GroundNormal);

	/** @return The wreck topples over faster and faster: share of the way to its rest rotation (0 to 1). */
	RTS_SURVIVAL_API float GetSettleAlpha(float ElapsedSeconds, float SettleSeconds);

	/** @return Location of the wreck actor that puts the centre of its box where the state says. */
	RTS_SURVIVAL_API FVector GetActorLocation(const FWreckAirFallState& State, const FWreckAirFallBody& Body);
}
