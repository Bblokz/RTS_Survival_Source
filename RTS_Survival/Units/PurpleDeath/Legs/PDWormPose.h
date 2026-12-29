// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDWormRig.h"
#include "PDWormTrail.h"

/** How the body of a worm is drawn: one joint per spine bone, then the head. World space. */
struct RTS_SURVIVAL_API FPDWormPose
{
	TArray<FVector> Joints;
	TArray<FQuat> Rotations;
	// How much thicker each bone is than at rest.
	TArray<double> Swellings;
	// First joint after which the body is free, or INDEX_NONE while it lies on its way as a whole.
	int32 FirstFree = INDEX_NONE;

	/**
	 * @brief Lays the bones on a way, the head at its end. No bone gets longer or shorter.
	 * @param Rig Skeleton.
	 * @param Way Places from tail to head, at least two.
	 * @param FreeLength How much of it, from the head on, is free to give way where it would bend too sharply.
	 * @param Seconds Since it was laid last; the free bones turn no faster than muscles can turn them.
	 * @param TurnSeconds How much later the free bones follow.
	 */
	void Lay(const FPDWormRig& Rig, const TArray<FPDWormPoint>& Way, double FreeLength, double Seconds, double TurnSeconds);
	/** Forgets how it lay, when it is put somewhere else. */
	void Forget() { M_Directions.Reset(); FirstFree = INDEX_NONE; }
	/** Turns each bone to the next joint; the up sides are carried along from the ones given. */
	void Turn(const TArray<FVector>& Ups, const FVector& HeadDirection);
	/** @return Largest angle between two bones that follow each other, in radians. */
	double GetSharpestBend() const;

	static FQuat MakeTurn(const FVector& Direction, const FVector& Up);

private:
	/**
	 * @brief Bends the free joints no more than they can. The head comes as near to its place as that allows.
	 * @param First Joint that stays, like all before it.
	 * @param HeadDirection Of the head; it is turned back too if it must.
	 */
	void LimitBends(const FPDWormRig& Rig, int32 First, FVector& HeadDirection);
	/** Lets the free bones turn no further than they can in this time. */
	void LimitTurns(const FPDWormRig& Rig, int32 First, double Most, double Follows, FVector& HeadDirection);
	void KeepDirections(const FVector& HeadDirection);
	/** @return Direction of the last piece of the way, at least this long. */
	static FVector GetEndDirection(const TArray<FPDWormPoint>& Way, double Length);
	/** @return Direction, turned towards Axis until it is within this angle of it. */
	static FVector KeepNear(const FVector& Direction, const FVector& Axis, double Angle);

	// Of each bone and the head, as it was laid last.
	TArray<FVector> M_Directions;
};
