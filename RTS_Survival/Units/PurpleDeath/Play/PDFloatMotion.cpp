// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDFloatMotion.h"

namespace PDFloatMotionStatics
{
	// A bend is cut by this much; the last point is reached exactly.
	constexpr double PassPointCm = 250.0;
	constexpr double ArrivedCm = 5.0;
	// Slower than this it does not turn into its way.
	constexpr double TurnFromCms = 40.0;
	// How strongly it glides to the height it should have, a second. It climbs in time and comes down softly.
	constexpr float UpPerSecond = 8.f;
	constexpr float DownPerSecond = 3.f;
	// The end of a climb is slower than the rest.
	constexpr float ClimbEndSeconds = 0.3f;
	// A wall that is only this much higher is no reason to wait.
	constexpr float NearlyUpCm = 15.f;
	constexpr float GlideSeconds = 0.7f;
}

float PDFloatClimb::GetSeconds(const float RiseCm, const FPDFloatLimits& Limits)
{
	return RiseCm <= 0.f ? 0.f : RiseCm / FMath::Max(Limits.RiseCms, 1.f) + PDFloatMotionStatics::ClimbEndSeconds;
}

float PDFloatClimb::GetHighest(const float Under, const TArray<FPDFloatWall>& Walls, const FPDFloatLimits& Limits)
{
	float Highest = Under;
	for (const FPDFloatWall& Wall : Walls)
	{
		const float ClimbsFrom = Limits.SpeedCms * GetSeconds(Wall.TopCm - Under, Limits);
		if (Wall.DistanceCm - StepCm <= ClimbsFrom)
		{
			Highest = FMath::Max(Highest, Wall.TopCm);
		}
	}
	return Highest;
}

float PDFloatClimb::GetSpeed(const float Height, const TArray<FPDFloatWall>& Walls, const FPDFloatLimits& Limits)
{
	float Speed = Limits.SpeedCms;
	for (const FPDFloatWall& Wall : Walls)
	{
		const float RiseCm = Wall.TopCm - Height;
		if (RiseCm > PDFloatMotionStatics::NearlyUpCm)
		{
			Speed = FMath::Min(Speed, FMath::Max(Wall.DistanceCm - StepCm, 0.f) / GetSeconds(RiseCm, Limits));
		}
	}
	return Speed;
}

void FPDFloatMotion::Start(const FVector& Place, const float Yaw)
{
	M_Way.Reset();
	M_Next = 0;
	M_Place = Place;
	M_Velocity = FVector::ZeroVector;
	M_Yaw = Yaw;
}

void FPDFloatMotion::SetWay(const TArray<FVector>& Way)
{
	M_Way = Way;
	M_Next = 0;
}

void FPDFloatMotion::PassPoints()
{
	while (M_Next < M_Way.Num() - 1 && FVector::DistSquared2D(M_Place, M_Way[M_Next])
		< FMath::Square(PDFloatMotionStatics::PassPointCm))
	{
		++M_Next;
	}
}

FVector FPDFloatMotion::GetNextLeg() const
{
	const FVector Leg = GetHasWay() ? M_Way[M_Next] - M_Place : M_Velocity * PDFloatMotionStatics::GlideSeconds;
	return Leg * FVector(1.0, 1.0, 0.0);
}

double FPDFloatMotion::GetWayLeft() const
{
	double Left = 0.0;
	FVector From = M_Place;
	for (int32 Index = M_Next; Index < M_Way.Num(); ++Index)
	{
		Left += FVector::Dist2D(From, M_Way[Index]);
		From = M_Way[Index];
	}
	return Left;
}

bool FPDFloatMotion::Update(const float DeltaSeconds, const FPDFloatLimits& Limits, const float Height)
{
	using namespace PDFloatMotionStatics;
	if (DeltaSeconds <= 0.f)
	{
		return false;
	}
	PassPoints();
	const bool bHadWay = GetHasWay();
	const double Left = GetWayLeft();
	const double Acceleration = Limits.AccelerationCmsPerSecond;
	// As fast as it can still brake from.
	const double Speed = FMath::Min(static_cast<double>(Limits.SpeedCms), FMath::Sqrt(2.0 * Acceleration * Left));
	const FVector ToNext = bHadWay ? (M_Way[M_Next] - M_Place) * FVector(1.0, 1.0, 0.0) : FVector::ZeroVector;
	const FVector Wanted = ToNext.GetSafeNormal() * Speed;
	const FVector Flat = FMath::VInterpConstantTo(M_Velocity * FVector(1.0, 1.0, 0.0), Wanted, DeltaSeconds, Acceleration);
	const FVector Move = Flat * DeltaSeconds;
	const bool bIsLastPoint = bHadWay && M_Next == M_Way.Num() - 1;
	const bool bArrives = bIsLastPoint && ToNext.Size() <= FMath::Max(ArrivedCm, Move.Size());
	M_Place += bArrives ? ToNext : Move;
	M_Velocity = bArrives ? FVector::ZeroVector : Flat;
	if (bArrives)
	{
		SetWay({});
	}
	UpdateHeight(DeltaSeconds, Limits, Height);
	if (Flat.Size() > TurnFromCms)
	{
		const float Turn = FMath::FindDeltaAngleDegrees(M_Yaw, static_cast<float>(Flat.Rotation().Yaw));
		const float Most = Limits.TurnDegreesPerSecond * DeltaSeconds;
		M_Yaw = FRotator::NormalizeAxis(M_Yaw + FMath::Clamp(Turn, -Most, Most));
	}
	return bArrives;
}

void FPDFloatMotion::UpdateHeight(const float DeltaSeconds, const FPDFloatLimits& Limits, const float Height)
{
	const double Before = M_Place.Z;
	const double Most = Limits.RiseCms * DeltaSeconds;
	const float PerSecond = Height > Before ? PDFloatMotionStatics::UpPerSecond : PDFloatMotionStatics::DownPerSecond;
	const double Share = 1.0 - FMath::Exp(-PerSecond * DeltaSeconds);
	M_Place.Z += FMath::Clamp((Height - Before) * Share, -Most, Most);
	M_Velocity.Z = (M_Place.Z - Before) / DeltaSeconds;
}

void FPDFloatFloor::Step(const float Top)
{
	if (Top <= M_Height + M_SteepestStep)
	{
		M_Height = Top;
	}
}
