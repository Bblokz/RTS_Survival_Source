// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief Angles and swing of a crane on a truck. Knows no world, so tests can run it. */
namespace RepairCraneMotion
{
	/**
	 * @brief Slew angles run from 0 to 360, measured from the nose, so that going from one to another always passes
	 * behind the truck and never over the cab.
	 * @param HullDirection Direction from the slew axis to the work, in the hull's space.
	 * @param MinAngleFromNose The crane never points nearer to the nose than this.
	 */
	inline float GetSlewAngleTowards(const FVector2D& HullDirection, const float MinAngleFromNose)
	{
		constexpr float FullTurn = 360.f;
		const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(HullDirection.Y, HullDirection.X)));
		return FMath::Clamp(FRotator::ClampAxis(Yaw), MinAngleFromNose, FullTurn - MinAngleFromNose);
	}

	/** @brief One slew step that slows down over the last degrees instead of stopping dead. */
	inline float StepSlew(const float Angle, const float WantedAngle, const float DegreesPerSecond, const float DeltaTime)
	{
		constexpr float SlowDownDegrees = 12.f;
		constexpr float SlowestShare = 0.08f;
		const float SpeedShare = FMath::Clamp(FMath::Abs(WantedAngle - Angle) / SlowDownDegrees, SlowestShare, 1.f);
		return FMath::FInterpConstantTo(Angle, WantedAngle, DeltaTime, DegreesPerSecond * SpeedShare);
	}
}

/** @brief The load's swing on the rope: a damped pendulum driven by the boom tip, in world space. */
struct FRepairCraneSwing
{
	const FVector2D& GetOffset() const { return M_Offset; }
	bool GetIsAtRest() const
	{
		constexpr float RestCm = 0.2f;
		return M_Offset.GetAbsMax() < RestCm && M_Velocity.GetAbsMax() < RestCm;
	}

	/**
	 * @brief Moves the load on.
	 * @param Tip Where the rope hangs now, seen from above.
	 * @param DeltaTime Time since the previous call.
	 * @param RopeLength Length of the rope in cm.
	 * @param Damping Share of the swing that dies away per second.
	 * @param MaxSwingDegrees Largest swing the load may reach.
	 */
	void Advance(const FVector2D& Tip, const float DeltaTime, const float RopeLength, const float Damping,
	             const float MaxSwingDegrees)
	{
		constexpr float MaxStepSeconds = 1.f / 60.f;
		constexpr int32 MaxSteps = 16;
		if (DeltaTime <= KINDA_SMALL_NUMBER)
		{
			return;
		}
		const FVector2D TipAcceleration = UpdateTip(Tip, DeltaTime);
		const float MaxOffset = RopeLength * FMath::Sin(FMath::DegreesToRadians(MaxSwingDegrees));
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaTime / MaxStepSeconds), 1, MaxSteps);
		const float StepSeconds = FMath::Min(DeltaTime / Steps, MaxStepSeconds);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			StepPendulum(TipAcceleration, StepSeconds, RopeLength, Damping, MaxOffset);
		}
	}

private:
	FVector2D M_Offset = FVector2D::ZeroVector;
	FVector2D M_Velocity = FVector2D::ZeroVector;
	FVector2D M_PreviousTip = FVector2D::ZeroVector;
	FVector2D M_PreviousTipVelocity = FVector2D::ZeroVector;
	bool bM_HasPreviousTip = false;

	/** @return Acceleration of the tip; zero after a pause, whose jump is no real movement. */
	FVector2D UpdateTip(const FVector2D& Tip, const float DeltaTime)
	{
		constexpr float LongestSampleSeconds = 0.1f;
		const bool bCanCompare = bM_HasPreviousTip && DeltaTime <= LongestSampleSeconds;
		const FVector2D TipVelocity = bCanCompare ? (Tip - M_PreviousTip) / DeltaTime : FVector2D::ZeroVector;
		const FVector2D TipAcceleration =
			bCanCompare ? (TipVelocity - M_PreviousTipVelocity) / DeltaTime : FVector2D::ZeroVector;
		M_PreviousTip = Tip;
		M_PreviousTipVelocity = TipVelocity;
		bM_HasPreviousTip = true;
		return TipAcceleration;
	}

	void StepPendulum(const FVector2D& TipAcceleration, const float StepSeconds, const float RopeLength,
	                  const float Damping, const float MaxOffset)
	{
		constexpr float GravityCmPerSecondSquared = 980.665f;
		constexpr float SpeedShareAfterLimit = 0.5f;
		const FVector2D Acceleration =
			M_Offset * (-GravityCmPerSecondSquared / RopeLength) - M_Velocity * Damping - TipAcceleration;
		M_Velocity += Acceleration * StepSeconds;
		M_Offset += M_Velocity * StepSeconds;
		if (M_Offset.Size() > MaxOffset)
		{
			M_Offset = M_Offset.GetSafeNormal() * MaxOffset;
			M_Velocity *= SpeedShareAfterLimit;
		}
	}
};
