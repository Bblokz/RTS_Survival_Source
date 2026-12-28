// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "TrackSuspensionSolver.generated.h"

struct FTrackRunningGearLayout;

/**
 * @brief Tuning of the springs under a tracked hull. Everything is per unit of vehicle mass, so the same numbers give a
 * light and a heavy vehicle the same ride.
 */
USTRUCT(BlueprintType)
struct FTrackSuspensionTuning
{
	GENERATED_BODY()

	// Damping of all springs together (1/s): lower lets the hull rock longer after a bump or a stop.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Suspension")
	float DampingRate = 10.f;

	// How much stiffer a wheel gets once it is pressed against its stop.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Suspension")
	float BumpStopStiffnessScale = 6.f;

	// Largest load on one wheel, as a multiple of its load at rest; keeps a steep edge from throwing the hull up.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Suspension")
	float MaxWheelLoadScale = 5.f;

	// Grip of a parked vehicle on the ground: what it takes to slide it down a slope or shove it aside.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Suspension")
	float ParkedFriction = 0.7f;

	// Where the tracks pull, from the centre of mass (0) down to the ground (1): higher makes it squat and dive more.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Suspension")
	float DriveHeightFactor = 0.5f;

	// How far a wheel rolls before the ground under it is looked up again; in between the slope found last is followed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Suspension")
	float RetraceDistance = 25.f;

	// Also look the ground up again after this many seconds, for vehicles that hardly move.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Suspension")
	float RetraceSeconds = 1.f;
};

/** The ground under one wheel as the last ray found it; the anim instance bends the track over the same samples. */
struct FTrackGroundSample
{
	FVector Point = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	bool bHasGround = false;
};

/**
 * @brief The ground the wheels of one side found last. Every wheel rolls over the spots the wheel ahead of it already
 * looked up, so only the leading wheel needs new rays as long as the vehicle drives on.
 */
struct FTrackGroundMemory
{
	void Reset();
	void Remember(const FTrackGroundSample& Sample, const double Seconds);

	/**
	 * @param OldestSeconds Spots looked up before this moment do not count.
	 * @param OutSeconds When the spot was looked up.
	 * @return The nearest spot within the distance, or nullptr.
	 */
	const FTrackGroundSample* FindNear(
		const FVector& Point,
		const float MaxDistance,
		const double OldestSeconds,
		double& OutSeconds) const;

private:
	// Enough for a hull length at one spot per 25 cm.
	static constexpr int32 NumSpots = 24;
	FTrackGroundSample M_Samples[NumSpots];
	double M_Seconds[NumSpots];
	int32 M_NumRemembered = 0;
	int32 M_NextSpot = 0;
};

/** The hull as the physics step sees it. */
struct FTrackHullState
{
	// Of the simulated body, not of its centre of mass.
	FVector Location = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	FVector CentreOfMass = FVector::ZeroVector;
	FVector LinearVelocity = FVector::ZeroVector;
	FVector AngularVelocity = FVector::ZeroVector;
};

/** What the springs do to the hull in one step: divide by nothing, multiply with the mass. */
struct FTrackSuspensionResult
{
	FVector ForcePerMass = FVector::ZeroVector;
	FVector TorquePerMass = FVector::ZeroVector;
	FVector GroundNormal = FVector::UpVector;
	// Height of the centre of mass over the ground plane.
	float CentreOfMassHeight = 0.f;
	int32 NumLoadedWheels = 0;
	bool bHasGroundPlane = false;
};

/** @brief Springs between the wheels of a tracked hull and the ground. Pure maths: no world, no physics engine. */
struct FTrackSuspensionSolver
{
	static constexpr int32 MaxPoints = 32;
	static constexpr float GravityAcceleration = 980.f;

	/**
	 * @brief Sets the wheels up so that the hull rests level at the height the mesh was drawn in.
	 * @param Layout Sizes of the running gear, at the size of the vehicle.
	 * @param Tuning Spring settings.
	 * @param AxleLocations Every ground axle in the space of the simulated body: first the left side, then the right.
	 * @param CentreOfMass Centre of mass in the same space.
	 */
	void Init(
		const FTrackRunningGearLayout& Layout,
		const FTrackSuspensionTuning& Tuning,
		TConstArrayView<FVector> AxleLocations,
		const FVector& CentreOfMass);

	int32 GetNumPoints() const { return M_NumPoints; }
	/** @return Lowest point of the track under a wheel at rest, in the space of the simulated body. */
	const FVector& GetContactPoint(const int32 PointIndex) const { return M_ContactPoints[PointIndex]; }

	/**
	 * @brief Works out how far the ground pushes a wheel up from its place at rest.
	 * @param ContactPoint World location of the lowest track point at rest.
	 * @param Up World up direction of the hull.
	 * @param Sample Ground under the wheel.
	 * @return Positive when pushed up, negative when the wheel may drop; no limit is applied.
	 */
	static float GetDeflection(const FVector& ContactPoint, const FVector& Up, const FTrackGroundSample& Sample);

	FTrackSuspensionResult Solve(const FTrackHullState& Hull, TConstArrayView<FTrackGroundSample> Samples) const;

	/**
	 * @brief Finds the plane under a hull that something else puts in place, whatever its springs would carry.
	 * @param bOnlyNearHull Leaves out ground far above or below the wheels, as under a hull that hangs over a ledge. Off
	 * for a hull that does not lean with the ground yet, because on a slope its ends are far off too.
	 * @return False when there is too little ground; the normal is left alone then.
	 */
	bool TryGetGroundPlane(
		const FTrackHullState& Hull,
		TConstArrayView<FTrackGroundSample> Samples,
		const bool bOnlyNearHull,
		FVector& OutNormal) const;

private:
	int32 M_NumPoints = 0;
	FVector M_ContactPoints[MaxPoints];
	// Halfway between the outermost wheels; tells front from back and left from right.
	FVector M_MiddleContact = FVector::ZeroVector;
	// Part of the vehicle's weight each wheel carries at rest; zero for the ends of the track.
	float M_RestLoadShares[MaxPoints];
	// How far a wheel has to drop to reach level ground; the first road wheel of the Tiger is drawn a bit higher.
	float M_RestDeflections[MaxPoints];
	float M_StiffnessPerPoint = 0.f;
	float M_DampingPerPoint = 0.f;
	float M_MaxCompression = 0.f;
	FTrackSuspensionTuning M_Tuning;

	void InitRestLoads(TConstArrayView<bool> IsRoadWheel, const FVector& CentreOfMass);
	float GetWheelForcePerMass(int32 PointIndex, float Deflection, float ClosingSpeed) const;
	void FitGroundPlane(
		const FTrackHullState& Hull,
		TConstArrayView<FVector> GroundPoints,
		TConstArrayView<bool> HasGround,
		FTrackSuspensionResult& InOutResult) const;
};
