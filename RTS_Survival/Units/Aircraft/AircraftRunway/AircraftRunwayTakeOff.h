// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "AircraftRunwayTakeOff.generated.h"

/** How an aircraft rolls and climbs on a runway take-off; the points come from the airstrip. */
USTRUCT(BlueprintType)
struct FAircraftRunwayTakeOffTuning
{
	GENERATED_BODY()

	// Speed at lift-off as a fraction of the aircraft's cruise speed (MaxMoveSpeed). The game's cruise speeds are low
	// (Il-2: 25 m/s), so a realistic fraction makes a long roll: 0.8 rolls the 154 m Berlin strip in ~15 s.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runway", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float LiftOffSpeedFraction = 0.8f;

	// Speed gain during the climb (cm/s^2) until the cruise speed is reached.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runway", meta = (ClampMin = "10.0"))
	float ClimbAcceleration = 900.f;

	// Height of the actor pivot above the runway points while rolling (the landing gear), cm.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runway")
	float GroundPivotHeight = 0.f;

	// Nose-up attitude while rolling (a tail-wheel aircraft sits tail down), degrees; eased out after lift-off.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runway", meta = (ClampMin = "-10.0", ClampMax = "20.0"))
	float RollPitchDegrees = 0.f;
};

/**
 * A conventional (non-VTOL) take-off from an airstrip, all points in world space: the aircraft rolls on the runway from
 * RollStart to LiftOff while speeding up, leaves the ground at LiftOff and climbs through ClimbOutPoints; the last
 * climb-out point is where the take-off ends and the aircraft flies on at that height.
 */
USTRUCT(BlueprintType)
struct FAircraftRunwayTakeOffRoute
{
	GENERATED_BODY()

	// Where the aircraft stands before it rolls (on the runway surface).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runway")
	FVector RollStart = FVector::ZeroVector;

	// Where the wheels leave the runway.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runway")
	FVector LiftOff = FVector::ZeroVector;

	// The climb after lift-off (at least one point, with its height): e.g. one over an obstacle, the last at cruise
	// height. The path curves smoothly through them and levels off at the last one.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runway")
	TArray<FVector> ClimbOutPoints;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runway")
	FAircraftRunwayTakeOffTuning Tuning;
};

/** Where a runway take-off is; the aircraft is landed while rolling and airborne from lift-off on. */
enum class EAircraftRunwayTakeOffPhase : uint8
{
	Inactive,
	Rolling,
	Climbing,
	Finished
};

/** The pose and speed a runway take-off wants this frame. */
struct FAircraftRunwayTakeOffPose
{
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	// Unit direction of travel.
	FVector Direction = FVector::ForwardVector;
	float Speed = 0.f;
};

/**
 * @brief Kinematic runway take-off flown by AAircraftMaster::StartRunwayTakeOff: Start builds the ground roll and a
 * smooth climb curve (arc-length sampled), Tick advances along them and returns the pose for the frame. No physics and
 * no flight model run while it is active; the aircraft hands over to its normal flight once the phase is Finished.
 */
class RTS_SURVIVAL_API FAircraftRunwayTakeOff
{
public:
	/**
	 * @brief Prepares the roll and the climb; the aircraft stands at the roll start with zero speed.
	 * @param Route Runway, lift-off and climb points (world).
	 * @param CruiseSpeed The aircraft's cruise speed (cm/s); the lift-off speed is a fraction of it.
	 * @return False when the route is unusable (no climb points, zero-length roll); nothing starts then.
	 */
	bool Start(const FAircraftRunwayTakeOffRoute& Route, const float CruiseSpeed);

	/**
	 * @brief Advances the take-off by DeltaTime.
	 * @param DeltaTime Frame time.
	 * @return The pose for this frame (the end pose once Finished).
	 */
	FAircraftRunwayTakeOffPose Tick(const float DeltaTime);

	/** @return The pose at the roll start, before any movement. */
	FAircraftRunwayTakeOffPose GetStartPose() const;

	EAircraftRunwayTakeOffPhase GetPhase() const { return M_Phase; }
	bool GetIsActive() const
	{
		return M_Phase == EAircraftRunwayTakeOffPhase::Rolling || M_Phase == EAircraftRunwayTakeOffPhase::Climbing;
	}

	void Reset();

	/** @return Total length of the climb curve (cm), for tests. */
	float GetClimbLength() const { return M_ClimbLength; }

private:
	FAircraftRunwayTakeOffRoute M_Route;
	EAircraftRunwayTakeOffPhase M_Phase = EAircraftRunwayTakeOffPhase::Inactive;

	FVector M_RollStart = FVector::ZeroVector;
	FVector M_RollDirection = FVector::ForwardVector;
	float M_RollLength = 0.f;
	float M_RollAcceleration = 0.f;
	float M_LiftOffSpeed = 0.f;
	float M_CruiseSpeed = 0.f;

	// Climb curve sampled at even parameter steps; M_ClimbDistances[i] is the arc length to M_ClimbSamples[i].
	TArray<FVector> M_ClimbSamples;
	TArray<float> M_ClimbDistances;
	float M_ClimbLength = 0.f;

	// Distance travelled in the current phase and the speed now.
	float M_PhaseDistance = 0.f;
	float M_Speed = 0.f;

	/**
	 * @brief Samples a Hermite curve through lift-off and the climb points: it leaves the runway level, passes each
	 * point with a Catmull-Rom tangent and arrives level at the last point.
	 */
	void BuildClimbCurve(const FVector& LiftOffPivot);

	FAircraftRunwayTakeOffPose GetRollPose() const;
	FAircraftRunwayTakeOffPose GetClimbPose() const;

	/** @return The point and travel direction at a distance along the climb curve. */
	void SampleClimbAtDistance(const float Distance, FVector& OutLocation, FVector& OutDirection) const;

	/** @return Pitch blend from the roll attitude to the flight path in the first metres after lift-off. */
	float GetLiftOffPitchBlend() const;
};
