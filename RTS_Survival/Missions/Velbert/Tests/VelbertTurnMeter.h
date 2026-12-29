// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class ATankMaster;

/** What one vehicle has done since the last report. */
struct FVelbertTurnRecord
{
	FString Name;
	FVector LastPlace = FVector::ZeroVector;
	double LastYaw = 0.0;
	double TravelledCm = 0.0;
	double TurningSeconds = 0.0;
	// The turn on the spot that still goes on.
	double RunSeconds = 0.0;
	double RunDegrees = 0.0;
	// The longest one.
	double WorstSeconds = 0.0;
	double WorstDegrees = 0.0;
	FVector WorstPlace = FVector::ZeroVector;
};

/**
 * @brief Watches how long vehicles turn without moving on; for test scripts only. A tank whose path point lies too high over
 * the ground turns at a corner until its order ends: that shows as one turn of far more than a full circle.
 * @note Step: call a few times per second for the world that runs.
 */
class FVelbertTurnMeter
{
public:
	void Step(const UWorld& World);
	/** @brief Writes one line per vehicle that moved or turned, and starts again from nothing. */
	void Report();

private:
	void Watch(const ATankMaster& Tank, double Seconds);

	TMap<TWeakObjectPtr<const ATankMaster>, FVelbertTurnRecord> M_Records;
	double M_LastTime = -1.0;
};
