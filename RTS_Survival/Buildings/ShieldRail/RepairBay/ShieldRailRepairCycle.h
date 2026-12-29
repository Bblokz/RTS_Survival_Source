// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief Where everything in the bay is now. */
struct FShieldRailRepairPose
{
	// Middle of the hull, along the way in.
	double VehicleX = 0.0;
	// All from 0 (at rest) to 1.
	double Roll = 0.0;
	double Clamps = 0.0;
	double Stand = 0.0;

	double GetRollDegrees() const;
};

/**
 * @brief The movements of the roll-over rings round one vehicle. It only knows where everything is and where it has to go, so
 * it can be turned back at any moment: the men step aside, the rings come level, the clamps open, the vehicle drives out.
 * Nothing in it knows the world.
 */
class FShieldRailRepairCycle
{
public:
	/** Takes a vehicle that stands before the bay. */
	void Start(double OutsideX, double ParkX);
	/** The vehicle has to come out: it is repaired, or it got another order. */
	void Finish() { bM_IsLeaving = true; }
	/** Everything at rest at once, for a bay without a vehicle. */
	void Reset();
	/** The vehicle is gone; what still moves goes back to its rest. */
	void LoseVehicle();
	/** While something stands on the way out, a vehicle that is ready to leave waits in the bay. */
	void SetIsWayOutFree(bool bIsFree) { bM_IsWayOutFree = bIsFree; }
	void Advance(double Seconds);

	const FShieldRailRepairPose& GetPose() const { return M_Pose; }
	bool GetHasVehicle() const { return bM_HasVehicle; }
	bool GetIsLeaving() const { return bM_IsLeaving; }
	/** @return Whether the vehicle lies on its side and the men are at it. */
	bool GetIsWelding() const;
	/** @return Whether the vehicle is before the bay again and can be given back. */
	bool GetIsOut() const;
	bool GetIsAtRest() const;
	/** @return How fast the vehicle drives now; below zero while it reverses in. */
	double GetDriveSpeed() const { return M_Speed; }

private:
	FShieldRailRepairPose M_Pose;
	double M_OutsideX = 0.0;
	double M_ParkX = 0.0;
	double M_Speed = 0.0;
	bool bM_HasVehicle = false;
	bool bM_IsLeaving = false;
	bool bM_IsWayOutFree = true;

	void AdvanceIn(double Seconds);
	void AdvanceOut(double Seconds);
	void Drive(double GoalX, double Seconds);
};
