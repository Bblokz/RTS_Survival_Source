// Copyright (C) Bas Blokzijl - All rights reserved.

#include "AircraftRunwayTakeOff.h"

#include "Algo/BinarySearch.h"

namespace AircraftRunwayTakeOffConstants
{
	constexpr int32 SamplesPerClimbSegment = 256;
	constexpr float MinRollLength = 100.f;
	// Distance after lift-off over which the nose goes from the roll attitude to the flight path.
	constexpr float LiftOffPitchBlendDistance = 1500.f;
	// Guards the lift-off tangent against two climb points on top of each other.
	constexpr float MinSegmentLength = 1.f;
}

bool FAircraftRunwayTakeOff::Start(const FAircraftRunwayTakeOffRoute& Route, const float CruiseSpeed)
{
	using namespace AircraftRunwayTakeOffConstants;
	Reset();
	const FVector RollVector = Route.LiftOff - Route.RollStart;
	const float RollLength = RollVector.Size2D();
	if (Route.ClimbOutPoints.IsEmpty() || RollLength < MinRollLength || CruiseSpeed <= KINDA_SMALL_NUMBER)
	{
		return false;
	}
	M_Route = Route;
	M_CruiseSpeed = CruiseSpeed;
	M_RollStart = Route.RollStart + FVector(0.f, 0.f, Route.Tuning.GroundPivotHeight);
	// The roll follows the runway, including its slope.
	M_RollDirection = RollVector.GetSafeNormal();
	M_RollLength = RollVector.Size();
	M_LiftOffSpeed = CruiseSpeed * FMath::Clamp(Route.Tuning.LiftOffSpeedFraction, 0.1f, 1.f);
	// v^2 = 2 a d: reach the lift-off speed exactly at the lift-off point.
	M_RollAcceleration = FMath::Square(M_LiftOffSpeed) / (2.f * M_RollLength);
	BuildClimbCurve(M_RollStart + M_RollDirection * M_RollLength);
	M_Phase = EAircraftRunwayTakeOffPhase::Rolling;
	return true;
}

void FAircraftRunwayTakeOff::Reset()
{
	M_Phase = EAircraftRunwayTakeOffPhase::Inactive;
	M_ClimbSamples.Reset();
	M_ClimbDistances.Reset();
	M_ClimbLength = 0.f;
	M_PhaseDistance = 0.f;
	M_Speed = 0.f;
}

FAircraftRunwayTakeOffPose FAircraftRunwayTakeOff::GetStartPose() const
{
	FAircraftRunwayTakeOffPose Pose;
	Pose.Location = M_RollStart;
	Pose.Direction = M_RollDirection;
	Pose.Rotation = FRotator(M_Route.Tuning.RollPitchDegrees, M_RollDirection.Rotation().Yaw, 0.f);
	Pose.Speed = 0.f;
	return Pose;
}

FAircraftRunwayTakeOffPose FAircraftRunwayTakeOff::Tick(const float DeltaTime)
{
	if (M_Phase == EAircraftRunwayTakeOffPhase::Rolling)
	{
		M_Speed = FMath::Min(M_Speed + M_RollAcceleration * DeltaTime, M_LiftOffSpeed);
		M_PhaseDistance += M_Speed * DeltaTime;
		if (M_PhaseDistance < M_RollLength)
		{
			return GetRollPose();
		}
		// Carry the distance past the lift-off point into the climb so the speed stays continuous.
		M_PhaseDistance -= M_RollLength;
		M_Phase = EAircraftRunwayTakeOffPhase::Climbing;
		return GetClimbPose();
	}
	if (M_Phase == EAircraftRunwayTakeOffPhase::Climbing)
	{
		M_Speed = FMath::Min(M_Speed + M_Route.Tuning.ClimbAcceleration * DeltaTime, M_CruiseSpeed);
		M_PhaseDistance += M_Speed * DeltaTime;
		if (M_PhaseDistance >= M_ClimbLength)
		{
			M_PhaseDistance = M_ClimbLength;
			M_Phase = EAircraftRunwayTakeOffPhase::Finished;
		}
		return GetClimbPose();
	}
	if (M_Phase == EAircraftRunwayTakeOffPhase::Finished)
	{
		return GetClimbPose();
	}
	return GetStartPose();
}

FAircraftRunwayTakeOffPose FAircraftRunwayTakeOff::GetRollPose() const
{
	FAircraftRunwayTakeOffPose Pose = GetStartPose();
	Pose.Location = M_RollStart + M_RollDirection * M_PhaseDistance;
	Pose.Speed = M_Speed;
	return Pose;
}

FAircraftRunwayTakeOffPose FAircraftRunwayTakeOff::GetClimbPose() const
{
	FAircraftRunwayTakeOffPose Pose;
	SampleClimbAtDistance(M_PhaseDistance, Pose.Location, Pose.Direction);
	const FRotator PathRotation = Pose.Direction.Rotation();
	const float Blend = GetLiftOffPitchBlend();
	const float Pitch = FMath::Lerp(M_Route.Tuning.RollPitchDegrees, PathRotation.Pitch, Blend);
	Pose.Rotation = FRotator(Pitch, PathRotation.Yaw, 0.f);
	Pose.Speed = M_Speed;
	return Pose;
}

float FAircraftRunwayTakeOff::GetLiftOffPitchBlend() const
{
	using namespace AircraftRunwayTakeOffConstants;
	const float Alpha = FMath::Clamp(M_PhaseDistance / LiftOffPitchBlendDistance, 0.f, 1.f);
	return FMath::SmoothStep(0.f, 1.f, Alpha);
}

void FAircraftRunwayTakeOff::BuildClimbCurve(const FVector& LiftOffPivot)
{
	using namespace AircraftRunwayTakeOffConstants;
	TArray<FVector> Points;
	Points.Add(LiftOffPivot);
	Points.Append(M_Route.ClimbOutPoints);

	const int32 LastIndex = Points.Num() - 1;
	TArray<FVector> Tangents;
	Tangents.SetNum(Points.Num());
	for (int32 PointIndex = 0; PointIndex <= LastIndex; ++PointIndex)
	{
		if (PointIndex == 0)
		{
			// Leaves the runway level along its heading, so the climb starts without a kink and never dips on a
			// runway that slopes down.
			const float FirstLength = FMath::Max(FVector::Dist(Points[0], Points[1]), MinSegmentLength);
			Tangents[PointIndex] = M_RollDirection.GetSafeNormal2D() * FirstLength;
			continue;
		}
		if (PointIndex == LastIndex)
		{
			// Arrives level at cruise height, heading on from the previous point.
			const FVector Arrival = Points[LastIndex] - Points[LastIndex - 1];
			Tangents[PointIndex] = FVector(Arrival.X, Arrival.Y, 0.f);
			continue;
		}
		Tangents[PointIndex] = (Points[PointIndex + 1] - Points[PointIndex - 1]) * 0.5f;
	}

	M_ClimbSamples.Reset();
	M_ClimbDistances.Reset();
	M_ClimbSamples.Add(Points[0]);
	M_ClimbDistances.Add(0.f);
	for (int32 SegmentIndex = 0; SegmentIndex < LastIndex; ++SegmentIndex)
	{
		for (int32 Step = 1; Step <= SamplesPerClimbSegment; ++Step)
		{
			const float Alpha = static_cast<float>(Step) / SamplesPerClimbSegment;
			const FVector Sample = FMath::CubicInterp(Points[SegmentIndex], Tangents[SegmentIndex],
			                                          Points[SegmentIndex + 1], Tangents[SegmentIndex + 1], Alpha);
			M_ClimbDistances.Add(M_ClimbDistances.Last() + FVector::Dist(M_ClimbSamples.Last(), Sample));
			M_ClimbSamples.Add(Sample);
		}
	}
	M_ClimbLength = M_ClimbDistances.Last();
}

void FAircraftRunwayTakeOff::SampleClimbAtDistance(const float Distance, FVector& OutLocation,
                                                    FVector& OutDirection) const
{
	if (M_ClimbSamples.Num() < 2)
	{
		OutLocation = M_RollStart + M_RollDirection * M_RollLength;
		OutDirection = M_RollDirection;
		return;
	}
	const float Clamped = FMath::Clamp(Distance, 0.f, M_ClimbLength);
	// First sample at or beyond the distance.
	int32 UpperIndex = Algo::LowerBound(M_ClimbDistances, Clamped);
	UpperIndex = FMath::Clamp(UpperIndex, 1, M_ClimbSamples.Num() - 1);
	const int32 LowerIndex = UpperIndex - 1;
	const float SegmentLength = M_ClimbDistances[UpperIndex] - M_ClimbDistances[LowerIndex];
	const float Alpha = SegmentLength > KINDA_SMALL_NUMBER
		                    ? (Clamped - M_ClimbDistances[LowerIndex]) / SegmentLength
		                    : 0.f;
	OutLocation = FMath::Lerp(M_ClimbSamples[LowerIndex], M_ClimbSamples[UpperIndex], Alpha);
	// Blend the chord directions around the sample points so the nose turns continuously, not in steps per sample.
	const FVector Chord = (M_ClimbSamples[UpperIndex] - M_ClimbSamples[LowerIndex]).GetSafeNormal();
	const bool bUseNext = Alpha >= 0.5f && UpperIndex + 1 < M_ClimbSamples.Num();
	const bool bUsePrevious = Alpha < 0.5f && LowerIndex > 0;
	FVector Neighbour = Chord;
	if (bUseNext)
	{
		Neighbour = (M_ClimbSamples[UpperIndex + 1] - M_ClimbSamples[UpperIndex]).GetSafeNormal();
	}
	else if (bUsePrevious)
	{
		Neighbour = (M_ClimbSamples[LowerIndex] - M_ClimbSamples[LowerIndex - 1]).GetSafeNormal();
	}
	const float NeighbourWeight = FMath::Abs(Alpha - 0.5f);
	OutDirection = FMath::Lerp(Chord, Neighbour, NeighbourWeight).GetSafeNormal();
	if (OutDirection.IsNearlyZero())
	{
		OutDirection = M_RollDirection;
	}
}
