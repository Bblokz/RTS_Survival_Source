// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRepairCycle.h"

#include "ShieldRailRepairLayout.h"

namespace ShieldRailRepairCyclePrivate
{
	constexpr double RollSeconds = 5.0;
	constexpr double ClampSeconds = 1.2;
	constexpr double StandSeconds = 2.0;
	constexpr double TopSpeed = 320.0;
	constexpr double Acceleration = 260.0;
	constexpr double NearEnough = 1.0;
	// Slower than this it would creep for ever.
	constexpr double SlowestSpeed = 15.0;

	/** @return Whether it is at its goal. */
	bool Step(double& Value, const double Goal, const double Seconds, const double Duration)
	{
		Value = FMath::FInterpConstantTo(Value, Goal, Seconds, 1.0 / Duration);
		return Value == Goal;
	}
}

double FShieldRailRepairPose::GetRollDegrees() const
{
	return FMath::SmoothStep(0.0, 1.0, Roll) * ShieldRailRepairLayout::RollDegrees;
}

void FShieldRailRepairCycle::Start(const double OutsideX, const double ParkX)
{
	M_OutsideX = OutsideX;
	M_ParkX = ParkX;
	M_Pose.VehicleX = OutsideX;
	M_Speed = 0.0;
	bM_HasVehicle = true;
	bM_IsLeaving = false;
	bM_IsWayOutFree = true;
}

void FShieldRailRepairCycle::Reset()
{
	*this = FShieldRailRepairCycle();
}

void FShieldRailRepairCycle::LoseVehicle()
{
	bM_HasVehicle = false;
	bM_IsLeaving = true;
	M_Speed = 0.0;
}

bool FShieldRailRepairCycle::GetIsWelding() const
{
	return bM_HasVehicle && not bM_IsLeaving && M_Pose.Roll >= 1.0 && M_Pose.Stand >= 1.0;
}

bool FShieldRailRepairCycle::GetIsOut() const
{
	return bM_HasVehicle && bM_IsLeaving && M_Pose.Clamps <= 0.0
		&& FMath::Abs(M_Pose.VehicleX - M_OutsideX) < ShieldRailRepairCyclePrivate::NearEnough;
}

bool FShieldRailRepairCycle::GetIsAtRest() const
{
	return not bM_HasVehicle && M_Pose.Roll <= 0.0 && M_Pose.Clamps <= 0.0 && M_Pose.Stand <= 0.0;
}

void FShieldRailRepairCycle::Advance(const double Seconds)
{
	if (bM_HasVehicle && not bM_IsLeaving)
	{
		AdvanceIn(Seconds);
		return;
	}
	AdvanceOut(Seconds);
}

void FShieldRailRepairCycle::AdvanceIn(const double Seconds)
{
	using namespace ShieldRailRepairCyclePrivate;
	if (M_Pose.VehicleX != M_ParkX)
	{
		Drive(M_ParkX, Seconds);
		return;
	}
	if (Step(M_Pose.Clamps, 1.0, Seconds, ClampSeconds) && Step(M_Pose.Roll, 1.0, Seconds, RollSeconds))
	{
		Step(M_Pose.Stand, 1.0, Seconds, StandSeconds);
	}
}

void FShieldRailRepairCycle::AdvanceOut(const double Seconds)
{
	using namespace ShieldRailRepairCyclePrivate;
	const bool bIsFree = Step(M_Pose.Stand, 0.0, Seconds, StandSeconds) && Step(M_Pose.Roll, 0.0, Seconds, RollSeconds)
		&& Step(M_Pose.Clamps, 0.0, Seconds, ClampSeconds);
	if (bIsFree && bM_IsWayOutFree && bM_HasVehicle && not GetIsOut())
	{
		Drive(M_OutsideX, Seconds);
	}
}

void FShieldRailRepairCycle::Drive(const double GoalX, const double Seconds)
{
	using namespace ShieldRailRepairCyclePrivate;
	const double Left = GoalX - M_Pose.VehicleX;
	if (FMath::Abs(Left) < NearEnough)
	{
		M_Pose.VehicleX = GoalX;
		M_Speed = 0.0;
		return;
	}
	// Never faster than it can still brake.
	const double Allowed = FMath::Clamp(FMath::Sqrt(2.0 * Acceleration * FMath::Abs(Left)), SlowestSpeed, TopSpeed);
	const double Wanted = FMath::Sign(Left) * Allowed;
	M_Speed = FMath::FInterpConstantTo(M_Speed, Wanted, Seconds, Acceleration);
	M_Speed = FMath::Clamp(M_Speed, -Allowed, Allowed);
	const double Travel = M_Speed * Seconds;
	const bool bIsPastGoal = Travel * Left > 0.0 && FMath::Abs(Travel) >= FMath::Abs(Left);
	M_Pose.VehicleX = bIsPastGoal ? GoalX : M_Pose.VehicleX + Travel;
	M_Speed = bIsPastGoal ? 0.0 : M_Speed;
}
