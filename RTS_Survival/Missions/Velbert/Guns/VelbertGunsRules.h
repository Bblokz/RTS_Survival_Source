// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** How a shell is thrown so that it lands on a point after a fixed time. */
struct FVelbertShellThrow
{
	FVector Velocity = FVector::ZeroVector;
	// Downwards, cm/s2.
	double Gravity = 0.0;
};

/** Where the spotter plane is and how it leans. */
struct FVelbertPlanePose
{
	FVector2D Place = FVector2D::ZeroVector;
	double Yaw = 0.0;
	// Positive leans to the right.
	double Roll = 0.0;
};

/** A plane as level ground touches it best. */
struct FVelbertSlope
{
	FVector Normal = FVector::UpVector;
	// How far the ground sticks out above the plane somewhere, cm.
	double HighestBump = 0.0;
};

/** @brief The arithmetic of howitzers, roads and the spotter plane, without a world. */
namespace VelbertGunsRules
{
	/**
	 * @brief Solves the arc by time instead of by gun, so every distance is reached.
	 * @param ApexCm Height of the arc above the straight line between both ends; the same for near and far targets.
	 */
	FVelbertShellThrow SolveThrow(const FVector& From, const FVector& To, double Seconds, double ApexCm);
	/** @return Where a thrown shell is after this time. */
	FVector GetPlaceOfShell(const FVector& From, const FVelbertShellThrow& Throw, double Seconds);

	/**
	 * @param AngleRoll 0-1, a random number.
	 * @param DistanceRoll 0-1, a random number.
	 * @return An offset inside the circle; every part of its area is equally likely.
	 */
	FVector2D GetScatter(double AngleRoll, double DistanceRoll, double SpreadCm);

	/** @return Which of the living guns fires this shell, or INDEX_NONE without guns. */
	int32 GetGunOfShell(int32 Shell, int32 GunCount);

	/** @return Offset of one unit in a row across the facing; the row is centred. */
	FVector GetRowOffset(int32 Index, int32 Count, double GapCm, double Yaw);

	/** @return Yaw from one place to another in degrees. */
	double GetYawTo(const FVector& From, const FVector& To);

	/**
	 * @brief Points within the radius are passed, the last one never is.
	 * @param Mouths Numbers of the points where a narrow lane begins; these have a radius of their own.
	 * @return The next point to drive to.
	 */
	int32 PassPoints(const FVector& Place, const TArray<FVector>& Way, int32 NextPoint, double RadiusCm,
	                 const TArray<int32>& Mouths = {}, double MouthRadiusCm = 0.0);

	/** @return How far a place in the lane due north of a pad is from the middle of the lane; -1 outside the lane. */
	double GetOffLane(const FVector& Place, const FVector& Pad, double LaneCm);
	/**
	 * @brief A gun that stops at the mouth of its lane still has the lane before it, so a stop counts there only from nearer than the mouth.
	 * @return How near a vehicle that stands still must be to its post to count as arrived.
	 */
	double GetStoppedRadius(double ArriveRadiusCm, double LaneCm, bool bHasLane);
	/** @return Road that is left, from the place over all points from NextPoint on. */
	double GetRemaining(const FVector& Place, const TArray<FVector>& Way, int32 NextPoint);
	/**
	 * @param Share 0 = start of the way, 1 = its end.
	 * @param OutNextPoint The point that comes after the answer.
	 */
	FVector GetPlaceOnWay(const TArray<FVector>& Way, double Share, int32& OutNextPoint);

	/** @return The point this far along the line; before its start and after its end the line goes on straight. */
	FVector2D GetPointAlong(const TArray<FVector2D>& Line, double AlongCm);
	/** @return Place, heading and lean of the plane; bends are rounded over BendCm before and after a corner. */
	FVelbertPlanePose GetPlanePose(const TArray<FVector2D>& Line, double AlongCm, double BendCm, double MostRoll);

	/** @return The heights, each the mean of itself and its neighbours up to Reach entries away. */
	TArray<double> Smooth(const TArray<double>& Heights, int32 Reach);
	/** @return The height at a place between the entries; the first and last one hold outside. */
	double GetHeightAt(const TArray<double>& Heights, double StepCm, double AlongCm);

	/** @param Rim Ground points round the middle, evenly spread and in order; an even number of them. */
	FVelbertSlope FitSlope(const FVector& Middle, const TArray<FVector>& Rim);
}

/**
 * @brief Keeps the picture of the plane smooth: the rules move in steps of a quarter second, the picture every frame.
 * Also flies on by itself when the rules forget the flight.
 */
struct FVelbertPlaneTrack
{
	// Along the line; negative before its first point.
	double AlongCm = 0.0;

	/**
	 * @brief The rules say where the plane is now. Jumps when the picture is too far off.
	 * @param SpeedCms Speed of the plane, with the time-lapse in it.
	 */
	void Correct(double RealAlongCm, double SpeedCms);
	/** @param SpeedCms Speed of the plane, with the time-lapse in it. */
	void Fly(double Seconds, double SpeedCms);

private:
	// What the picture still has to make up.
	double M_Error = 0.0;
};
