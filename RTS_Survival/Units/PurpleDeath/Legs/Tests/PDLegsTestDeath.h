// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Units/PurpleDeath/Legs/PDLegsSolver.h"

class FAutomationTestBase;

/** How a creature with legs dies in a test. */
struct FPDTestDeath
{
	uint32 Seed = 1;
	double FrameSeconds = 1.0 / 60.0;
	// Speed forward until it is hit.
	double Speed = 0.0;
	bool bIsSquad = false;
	FVector Push = FVector::ZeroVector;
	// Carried on its back, in the space of the resting body.
	TArray<FPDHullBall> Load;
};

/** What a player sees of it. Lengths are shares of the longest leg. */
struct FPDTestDeathResult
{
	double RollDegrees = 0.0;
	// Direction in which the head lies in the end, seen from the hips.
	FVector FallsTo = FVector::ZeroVector;
	double SecondsToLie = 0.0;
	double LargestStretch = 0.0;
	// Of joints and claws, compared to sqrt(gravity * leg length).
	double FastestJoint = 0.0;
	double DeepestJoint = 0.0;
	double DeepestBody = 0.0;
	// Gap below the head and below the whole body when it lies.
	double HeadGap = 0.0;
	double BodyGap = 0.0;
	double Curled = 0.0;
	// Of a claw while the body already lies still.
	double LateTwitch = 0.0;
	// Speed at which the body moved last, in leg lengths per second: it has to come to rest and not be stopped.
	double LastSpeed = 0.0;
	double TopWhenRemoved = 0.0;
	// Error of the drawn claws when the actor itself is moved down with the body.
	double LeftBehind = 0.0;
};

FPDTestDeathResult WatchTestDeath(const FPDLegRig& Rig, const FPDTestDeath& Death);

/** Checks what every creature with legs has to do when it dies. */
void CheckTestDeath(FAutomationTestBase& Test, const FString& Where, const FPDTestDeath& Death, const FPDTestDeathResult& Result);

#endif
