// Copyright (C) Bas Blokzijl - All rights reserved.
// The rules of the Charge that need no map; the automation test calls all of them.

#pragma once

#include "CoreMinimal.h"

enum class ETankSubtype : uint8;

/** How a vehicle takes the Ram's charge. */
enum class EPDRamWeight : uint8
{
	Car,
	Light,
	Medium,
	Heavy,
	// Too heavy or held to the ground: damaged, never rolled.
	Fixed
};

/** A hull on the ground plane. */
struct FPDRamRect
{
	FVector2D Center = FVector2D::ZeroVector;
	// Normalized.
	FVector2D Forward = FVector2D(1.f, 0.f);
	float HalfLength = 0.f;
	float HalfWidth = 0.f;

	bool GetOverlaps(const FPDRamRect& Other) const;
	bool GetContains(const FVector2D& Point) const;
	FPDRamRect Expanded(float Cm) const;
};

/** Everything that says where a rolling hull is at any moment of its roll. */
struct FPDRamRollPath
{
	// Middle of the collision box in the world, at the start and as it lands.
	FVector StartCenter = FVector::ZeroVector;
	FVector EndCenter = FVector::ZeroVector;
	FQuat StartRotation = FQuat::Identity;
	// Upright on the ground it lands on.
	FQuat EndRotation = FQuat::Identity;
	// Flat and normalized: the long axis of the hull, so that it goes over its side and never nose over tail.
	FVector RollAxis = FVector::ForwardVector;
	float RollSign = 1.f;
	// Middle of the collision box from the actor's origin, scaled.
	FVector LocalCenter = FVector::ZeroVector;
	FVector Scale = FVector::OneVector;
	float HalfWidth = 0.f;
	float HalfHeight = 0.f;
	float HopCm = 0.f;
};

namespace PDAbilityChargeRules
{
	/** @brief Weight class from the tank subtype. What no list names (nomadic trucks, odd vehicles) is Medium. */
	EPDRamWeight GetWeight(ETankSubtype Subtype);

	/** @return How far this weight is thrown when there is room; 0 for Fixed. */
	float GetPushDistanceCm(EPDRamWeight Weight);

	/** @return The distances to try, furthest first; empty for Fixed. */
	TArray<float> GetTryDistancesCm(EPDRamWeight Weight);

	/** @return +1 when the victim is right of the rush line (or on it), -1 when it is left. */
	float GetSideSign(const FVector2D& RamLocation, const FVector2D& RushDirection, const FVector2D& Victim);

	/** @return The way of the push: this many degrees off the rush line, to the side of SideSign. */
	FVector2D GetPushDirection(const FVector2D& RushDirection, float SideSign, float DegreesFromRush);

	/**
	 * @brief Chooses where a struck hull lands, before anything moves. First only places clear of the rest of the rush,
	 * full distance before shorter ones, the near side before the far side.
	 * @param IsGood Whether the hull can land with its middle there; bMustClearPath also forbids the Ram's way.
	 * The last call that answered true was for the returned place.
	 * @return Unset when nothing fits: the vehicle is not moved.
	 */
	TOptional<FVector2D> ChooseLanding(const FVector2D& Victim, const FVector2D& RushDirection, float SideSign,
	                                   EPDRamWeight Weight,
	                                   TFunctionRef<bool(const FVector2D& Place, bool bMustClearPath)> IsGood);

	/** @return Length of the rush towards a place this far away. */
	float GetRushLengthCm(float DistanceToPointCm);

	float GetRollSeconds(float DistanceCm);

	/** @return The turn about RollAxis that makes the top of the hull go over towards PushDirection. */
	float GetRollSign(const FVector& RollAxis, const FVector2D& PushDirection);

	/**
	 * @brief Actor transform during the roll: one full turn about the long axis while the hull slides to the landing.
	 * @param Alpha 0 is the start, 1 stands upright on the landing.
	 */
	FTransform GetRollTransform(const FPDRamRollPath& Path, float Alpha);
}
