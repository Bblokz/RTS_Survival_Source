// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

/**
 * @brief Tells how long a vehicle has stood still, read from its place instead of its velocity: the clients' copies of
 * a networked match are moved by the host and have no velocity of their own.
 */
struct FVehicleStandStill
{
	/**
	 * @brief Call on a fixed interval.
	 * @param Vehicle Vehicle to watch; always the same one.
	 * @param IntervalSeconds Time since the previous call.
	 * @param StandingSpeed Slower than this (cm/s) counts as standing; recoil rocks a parked vehicle a little.
	 * @param bTurningCounts Whether turning on the spot counts as moving.
	 * @return Seconds it has stood still; 0 while it drives or turns.
	 */
	float Update(const AActor& Vehicle, const float IntervalSeconds, const float StandingSpeed,
	             const bool bTurningCounts = true)
	{
		constexpr float StandingYawPerSecond = 4.f;
		const FVector Location = Vehicle.GetActorLocation();
		const float Yaw = Vehicle.GetActorRotation().Yaw;
		const bool bHasMoved = not bM_HasPreviousPlace
			|| FVector::Dist2D(Location, M_PreviousLocation) > StandingSpeed * IntervalSeconds
			|| (bTurningCounts
				&& FMath::Abs(FMath::FindDeltaAngleDegrees(M_PreviousYaw, Yaw)) > StandingYawPerSecond * IntervalSeconds);
		M_PreviousLocation = Location;
		M_PreviousYaw = Yaw;
		bM_HasPreviousPlace = true;
		M_SecondsStill = bHasMoved ? 0.f : M_SecondsStill + IntervalSeconds;
		return M_SecondsStill;
	}

	float GetSecondsStill() const { return M_SecondsStill; }

	/** Starts counting again, for work that needs its full time from now. */
	void Restart() { M_SecondsStill = 0.f; }

private:
	FVector M_PreviousLocation = FVector::ZeroVector;
	float M_PreviousYaw = 0.f;
	float M_SecondsStill = 0.f;
	bool bM_HasPreviousPlace = false;
};
