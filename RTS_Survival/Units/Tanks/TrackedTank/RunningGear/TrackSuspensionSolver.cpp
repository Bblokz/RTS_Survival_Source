// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrackSuspensionSolver.h"

#include "TrackLinkPath.h"

namespace TrackSuspensionSolverPrivate
{
	// Ground further off than this belongs to a cliff or a ledge, not to the plane the hull stands on.
	constexpr float MaxPlaneDeflection = 60.f;
	constexpr float SmallestUpAlongNormal = 0.2f;
	constexpr int32 FewestLoadedWheels = 4;

	/** Collects points on two sides of the hull and gives the line from the middle of one to the middle of the other. */
	struct FSidePair
	{
		FVector PositiveSum = FVector::ZeroVector;
		FVector NegativeSum = FVector::ZeroVector;
		int32 NumPositive = 0;
		int32 NumNegative = 0;

		void Add(const FVector& Point, const bool bIsPositive)
		{
			(bIsPositive ? PositiveSum : NegativeSum) += Point;
			++(bIsPositive ? NumPositive : NumNegative);
		}

		bool GetIsComplete() const { return NumPositive > 0 && NumNegative > 0; }
		FVector GetSpan() const { return PositiveSum / NumPositive - NegativeSum / NumNegative; }
	};
}

void FTrackGroundMemory::Reset()
{
	M_NumRemembered = 0;
	M_NextSpot = 0;
}

void FTrackGroundMemory::Remember(const FTrackGroundSample& Sample, const double Seconds)
{
	M_Samples[M_NextSpot] = Sample;
	M_Seconds[M_NextSpot] = Seconds;
	M_NextSpot = (M_NextSpot + 1) % NumSpots;
	M_NumRemembered = FMath::Min(M_NumRemembered + 1, NumSpots);
}

const FTrackGroundSample* FTrackGroundMemory::FindNear(
	const FVector& Point,
	const float MaxDistance,
	const double OldestSeconds,
	double& OutSeconds) const
{
	const FTrackGroundSample* Nearest = nullptr;
	double SmallestDistanceSquared = FMath::Square(static_cast<double>(MaxDistance));
	for (int32 SpotIndex = 0; SpotIndex < M_NumRemembered; ++SpotIndex)
	{
		const double DistanceSquared = FVector::DistSquaredXY(M_Samples[SpotIndex].Point, Point);
		if (DistanceSquared >= SmallestDistanceSquared || M_Seconds[SpotIndex] < OldestSeconds)
		{
			continue;
		}
		SmallestDistanceSquared = DistanceSquared;
		Nearest = &M_Samples[SpotIndex];
		OutSeconds = M_Seconds[SpotIndex];
	}
	return Nearest;
}

void FTrackSuspensionSolver::Init(
	const FTrackRunningGearLayout& Layout,
	const FTrackSuspensionTuning& Tuning,
	const TConstArrayView<FVector> AxleLocations,
	const FVector& CentreOfMass)
{
	M_Tuning = Tuning;
	M_MaxCompression = Layout.MaxCompression;
	M_NumPoints = FMath::Min(AxleLocations.Num(), MaxPoints);
	bool IsRoadWheel[MaxPoints];
	int32 NumRoadWheels = 0;
	double GroundLevel = MAX_dbl;
	const int32 NumAxles = FMath::Max(1, Layout.GetNumGroundAxles());
	FBox ContactBox(ForceInit);
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		const int32 AxleIndex = PointIndex % NumAxles;
		IsRoadWheel[PointIndex] = Layout.GetIsSprung(AxleIndex);
		NumRoadWheels += IsRoadWheel[PointIndex] ? 1 : 0;
		M_ContactPoints[PointIndex] = AxleLocations[PointIndex]
			- FVector(0.f, 0.f, Layout.GetAxleToGround(AxleIndex));
		GroundLevel = FMath::Min(GroundLevel, M_ContactPoints[PointIndex].Z);
		ContactBox += M_ContactPoints[PointIndex];
	}
	M_MiddleContact = ContactBox.GetCenter();
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		M_RestDeflections[PointIndex] = IsRoadWheel[PointIndex] ? GroundLevel - M_ContactPoints[PointIndex].Z : 0.f;
	}
	NumRoadWheels = FMath::Max(1, NumRoadWheels);
	// The springs give by MaxDroop under the vehicle's own weight, so a wheel at full droop just carries nothing.
	M_StiffnessPerPoint = GravityAcceleration / FMath::Max(1.f, Layout.MaxDroop) / NumRoadWheels;
	M_DampingPerPoint = Tuning.DampingRate / NumRoadWheels;
	InitRestLoads(MakeArrayView(IsRoadWheel, M_NumPoints), CentreOfMass);
}

void FTrackSuspensionSolver::InitRestLoads(const TConstArrayView<bool> IsRoadWheel, const FVector& CentreOfMass)
{
	FVector2D Middle = FVector2D::ZeroVector;
	int32 NumRoadWheels = 0;
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		if (IsRoadWheel[PointIndex])
		{
			Middle += FVector2D(M_ContactPoints[PointIndex]);
			++NumRoadWheels;
		}
	}
	NumRoadWheels = FMath::Max(1, NumRoadWheels);
	Middle /= NumRoadWheels;
	FVector2D SquaredSpread = FVector2D::ZeroVector;
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		const FVector2D Offset = FVector2D(M_ContactPoints[PointIndex]) - Middle;
		SquaredSpread += IsRoadWheel[PointIndex] ? Offset * Offset : FVector2D::ZeroVector;
	}
	// Loads that change evenly along the hull, so that together they carry the weight right under its centre.
	const FVector2D Lean = (FVector2D(CentreOfMass) - Middle)
		/ FVector2D(FMath::Max(1.0, SquaredSpread.X), FMath::Max(1.0, SquaredSpread.Y));
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		const FVector2D Offset = FVector2D(M_ContactPoints[PointIndex]) - Middle;
		M_RestLoadShares[PointIndex] = IsRoadWheel[PointIndex]
			? FMath::Max(0.0, 1.0 / NumRoadWheels + FVector2D::DotProduct(Offset, Lean))
			: 0.f;
	}
}

float FTrackSuspensionSolver::GetDeflection(
	const FVector& ContactPoint,
	const FVector& Up,
	const FTrackGroundSample& Sample)
{
	const double UpAlongNormal = FMath::Max(
		FVector::DotProduct(Up, Sample.Normal),
		static_cast<double>(TrackSuspensionSolverPrivate::SmallestUpAlongNormal));
	return FVector::DotProduct(Sample.Point - ContactPoint, Sample.Normal) / UpAlongNormal;
}

float FTrackSuspensionSolver::GetWheelForcePerMass(
	const int32 PointIndex,
	const float Deflection,
	const float ClosingSpeed) const
{
	const float RestForce = M_RestLoadShares[PointIndex] * GravityAcceleration;
	float SpringForce = RestForce + (Deflection - M_RestDeflections[PointIndex]) * M_StiffnessPerPoint;
	SpringForce += FMath::Max(0.f, Deflection - M_MaxCompression)
		* M_StiffnessPerPoint * M_Tuning.BumpStopStiffnessScale;
	if (SpringForce <= 0.f)
	{
		return 0.f;
	}
	const float LargestForce = GravityAcceleration * M_Tuning.MaxWheelLoadScale / M_NumPoints;
	return FMath::Clamp(SpringForce + ClosingSpeed * M_DampingPerPoint, 0.f, LargestForce);
}

FTrackSuspensionResult FTrackSuspensionSolver::Solve(
	const FTrackHullState& Hull,
	const TConstArrayView<FTrackGroundSample> Samples) const
{
	FTrackSuspensionResult Result;
	if (M_NumPoints == 0 || Samples.Num() < M_NumPoints)
	{
		return Result;
	}
	const FVector Up = Hull.Rotation.GetUpVector();
	FVector GroundPoints[MaxPoints];
	bool HasGround[MaxPoints];
	float WheelForces[MaxPoints];
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		const FTrackGroundSample& Sample = Samples[PointIndex];
		const FVector ContactPoint = Hull.Location + Hull.Rotation.RotateVector(M_ContactPoints[PointIndex]);
		const float Deflection = GetDeflection(ContactPoint, Up, Sample);
		HasGround[PointIndex] = Sample.bHasGround &&
			FMath::Abs(Deflection) < TrackSuspensionSolverPrivate::MaxPlaneDeflection;
		WheelForces[PointIndex] = 0.f;
		if (not Sample.bHasGround)
		{
			continue;
		}
		const FVector ContactVelocity = Hull.LinearVelocity +
			FVector::CrossProduct(Hull.AngularVelocity, ContactPoint - Hull.CentreOfMass);
		const float ClosingSpeed = -FVector::DotProduct(ContactVelocity, Sample.Normal);
		GroundPoints[PointIndex] = ContactPoint + Up * Deflection;
		WheelForces[PointIndex] = GetWheelForcePerMass(PointIndex, Deflection, ClosingSpeed);
		Result.NumLoadedWheels += WheelForces[PointIndex] > 0.f ? 1 : 0;
	}
	FitGroundPlane(Hull, MakeArrayView(GroundPoints, M_NumPoints), MakeArrayView(HasGround, M_NumPoints), Result);

	const FVector ForceDirection = Result.bHasGroundPlane ? Result.GroundNormal : Up;
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		if (WheelForces[PointIndex] <= 0.f)
		{
			continue;
		}
		const FVector WheelForce = ForceDirection * WheelForces[PointIndex];
		Result.ForcePerMass += WheelForce;
		Result.TorquePerMass += FVector::CrossProduct(GroundPoints[PointIndex] - Hull.CentreOfMass, WheelForce);
	}
	return Result;
}

bool FTrackSuspensionSolver::TryGetGroundPlane(
	const FTrackHullState& Hull,
	const TConstArrayView<FTrackGroundSample> Samples,
	const bool bOnlyNearHull,
	FVector& OutNormal) const
{
	if (M_NumPoints == 0 || Samples.Num() < M_NumPoints)
	{
		return false;
	}
	const FVector Up = Hull.Rotation.GetUpVector();
	FVector GroundPoints[MaxPoints];
	bool HasGround[MaxPoints];
	FTrackSuspensionResult Result;
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		const FVector ContactPoint = Hull.Location + Hull.Rotation.RotateVector(M_ContactPoints[PointIndex]);
		const float Deflection = GetDeflection(ContactPoint, Up, Samples[PointIndex]);
		HasGround[PointIndex] = Samples[PointIndex].bHasGround &&
			(not bOnlyNearHull || FMath::Abs(Deflection) < TrackSuspensionSolverPrivate::MaxPlaneDeflection);
		GroundPoints[PointIndex] = ContactPoint + Up * Deflection;
		// Whatever puts the hull in place carries it, so every wheel with ground counts.
		Result.NumLoadedWheels += HasGround[PointIndex] ? 1 : 0;
	}
	FitGroundPlane(Hull, MakeArrayView(GroundPoints, M_NumPoints), MakeArrayView(HasGround, M_NumPoints), Result);
	if (Result.bHasGroundPlane)
	{
		OutNormal = Result.GroundNormal;
	}
	return Result.bHasGroundPlane;
}

void FTrackSuspensionSolver::FitGroundPlane(
	const FTrackHullState& Hull,
	const TConstArrayView<FVector> GroundPoints,
	const TConstArrayView<bool> HasGround,
	FTrackSuspensionResult& InOutResult) const
{
	using namespace TrackSuspensionSolverPrivate;
	FSidePair FrontToBack;
	FSidePair RightToLeft;
	FVector Sum = FVector::ZeroVector;
	int32 NumPoints = 0;
	for (int32 PointIndex = 0; PointIndex < M_NumPoints; ++PointIndex)
	{
		if (not HasGround[PointIndex])
		{
			continue;
		}
		FrontToBack.Add(GroundPoints[PointIndex], M_ContactPoints[PointIndex].X > M_MiddleContact.X);
		RightToLeft.Add(GroundPoints[PointIndex], M_ContactPoints[PointIndex].Y > M_MiddleContact.Y);
		Sum += GroundPoints[PointIndex];
		++NumPoints;
	}
	if (InOutResult.NumLoadedWheels < FewestLoadedWheels || not FrontToBack.GetIsComplete()
		|| not RightToLeft.GetIsComplete())
	{
		return;
	}
	const FVector Normal = FVector::CrossProduct(FrontToBack.GetSpan(), RightToLeft.GetSpan()).GetSafeNormal();
	if (Normal.Z < SmallestUpAlongNormal)
	{
		return;
	}
	InOutResult.bHasGroundPlane = true;
	InOutResult.GroundNormal = Normal;
	InOutResult.CentreOfMassHeight = FVector::DotProduct(Hull.CentreOfMass - Sum / NumPoints, Normal);
}
