// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** How something that floats may move. */
struct FPDFloatLimits
{
	float SpeedCms = 0.f;
	// Also how it brakes.
	float AccelerationCmsPerSecond = 0.f;
	float TurnDegreesPerSecond = 0.f;
	float RiseCms = 0.f;
};

/** A wall on its way, no higher than it can float over. */
struct FPDFloatWall
{
	float DistanceCm = 0.f;
	float TopCm = 0.f;
};

/** When something that floats has to rise for the walls before it, so that it never goes through one. */
namespace PDFloatClimb
{
	// Between two looks along its way.
	constexpr float StepCm = 150.f;

	/** @return How long it takes to rise this much. */
	RTS_SURVIVAL_API float GetSeconds(float RiseCm, const FPDFloatLimits& Limits);
	/**
	 * @param Under Highest thing under it.
	 * @param Walls What is before it.
	 * @param Limits How it may move.
	 * @return Highest thing it has to be above now.
	 */
	RTS_SURVIVAL_API float GetHighest(float Under, const TArray<FPDFloatWall>& Walls, const FPDFloatLimits& Limits);
	/** @return How fast it may go on, so that it is up in time. @param Height Where it is now. */
	RTS_SURVIVAL_API float GetSpeed(float Height, const TArray<FPDFloatWall>& Walls, const FPDFloatLimits& Limits);
}

/**
 * What a floating creature does each frame, without the world: it glides along points, brakes for the last one and
 * follows the height of what is under it. Nothing pushes it, so it needs no physics.
 */
class RTS_SURVIVAL_API FPDFloatMotion
{
public:
	void Start(const FVector& Place, float Yaw);
	/** @param Way Points to glide through, the last one is where it stops. Empty: it brakes where it is. */
	void SetWay(const TArray<FVector>& Way);
	void Stop() { SetWay({}); }

	/**
	 * @param DeltaSeconds Length of the frame.
	 * @param Limits How it may move.
	 * @param Height Where its feet belong here.
	 * @return True once, in the frame in which it comes to rest on its last point.
	 */
	bool Update(float DeltaSeconds, const FPDFloatLimits& Limits, float Height);

	bool GetHasWay() const { return M_Next < M_Way.Num(); }
	/** @return Where it goes; its own place without a way. */
	FVector GetGoal() const { return GetHasWay() ? M_Way.Last() : M_Place; }
	/** @return To its next point, level; without a way where it still glides to. */
	FVector GetNextLeg() const;
	const FVector& GetPlace() const { return M_Place; }
	const FVector& GetVelocity() const { return M_Velocity; }
	float GetYaw() const { return M_Yaw; }
	/** Keeps the turn that something else gave it. */
	void SetYaw(const float Yaw) { M_Yaw = Yaw; }

private:
	TArray<FVector> M_Way;
	int32 M_Next = 0;
	FVector M_Place = FVector::ZeroVector;
	FVector M_Velocity = FVector::ZeroVector;
	float M_Yaw = 0.f;

	void PassPoints();
	double GetWayLeft() const;
	void UpdateHeight(float DeltaSeconds, const FPDFloatLimits& Limits, float Height);
};

/**
 * The ground a floating creature counts from, walked along step by step: a slope is ground, the top of a wall is not.
 * Without the difference it would climb a house wall by wall.
 */
class RTS_SURVIVAL_API FPDFloatFloor
{
public:
	/** @param SteepestStepCm Highest rise between two steps that is still ground. */
	FPDFloatFloor(const float Height, const float SteepestStepCm) : M_Height(Height), M_SteepestStep(SteepestStepCm) {}

	/** @param Top Highest thing at this step. */
	void Step(float Top);
	float GetHeight() const { return M_Height; }

private:
	float M_Height;
	float M_SteepestStep;
};
