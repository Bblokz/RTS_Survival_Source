// Copyright (C) Bas Blokzijl - All rights reserved.
// The rules of Sinkhole that need no map; the automation test calls all of them.

#pragma once

#include "CoreMinimal.h"

/** What Sinkhole has to know about a vehicle to say whether it can be dragged down. */
struct FPDSinkholeVictim
{
	// Trains are not.
	bool bIsTrackedVehicle = false;
	bool bIsAlive = false;
	bool bIsHostile = false;
	// Not under or above the ground, not riding on or carried by anything, not taken by the growth.
	bool bIsOnTheGround = false;
	// A nomadic truck that stands as a building.
	bool bIsDeployedBuilding = false;
	// Dug in, rooted, laying a bridge or driving to its building place.
	bool bIsAnchored = false;
	bool bIsTooHeavy = false;
	// Towing something or being towed; the hitch would be torn.
	bool bIsInTow = false;
	bool bIsOnStructure = false;
	// Its hull is not moved by physics: already sunk, rolled by a charge or held some other way.
	bool bIsHeld = false;
};

/** How far down the vehicle is over time. */
struct FPDSinkholeClock
{
	float Seconds = 0.f;
	// 0 stands where it stood, 1 is all the way down.
	float Alpha = 0.f;
	bool bIsRising = false;

	void Advance(float DeltaSeconds);
	/** Starts the way up from wherever it is. */
	void LetGo() { bIsRising = true; }
	bool GetIsOver() const { return bIsRising && Alpha <= 0.f; }
};

namespace PDSinkholeRules
{
	bool GetCanBeDragged(const FPDSinkholeVictim& Victim);

	/**
	 * @param HullHeightCm Of the chassis collision.
	 * @param WholeHeightCm From the belly to the highest point of the turrets.
	 */
	float GetSinkDepthCm(float HullHeightCm, float WholeHeightCm);

	/**
	 * @brief Weapons aim at fixed points of a vehicle, which go into the soil with it.
	 * @param AimAboveBellyCm Lowest aim point of the vehicle as it stands.
	 * @param DepthCm How far down it is now.
	 * @return How much to lift the aim points, so that shots still meet what sticks out.
	 */
	float GetAimLiftCm(float AimAboveBellyCm, float DepthCm, float WholeHeightCm);

	/**
	 * @param Start Actor transform as it was seized.
	 * @param BellyPivot Point of the ground under the middle of the hull.
	 * @param TowardsWorm Flat direction to the side that goes down furthest.
	 * @param Amount 0 gives Start exactly, 1 is DepthCm down and leaning over.
	 */
	FTransform GetSunkTransform(const FTransform& Start, const FVector& BellyPivot, const FVector& TowardsWorm,
	                            float DepthCm, float Amount);
}
