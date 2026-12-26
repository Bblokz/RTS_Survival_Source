// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckAirFallMath.h"

namespace WreckAirFallMathConstants
{
	constexpr float HalfOfSquare = 0.5f;
	// Steeper than this the trace hit a wall or a rock face; the wreck lies level there.
	constexpr float MinGroundNormalZ = 0.6f;
}

namespace WreckAirFallMathHelpers
{
	FVector GetUsableNormal(const FVector& GroundNormal)
	{
		return GroundNormal.Z >= WreckAirFallMathConstants::MinGroundNormalZ ? GroundNormal : FVector::UpVector;
	}
}

float FWreckAirFallMath::GetReach(const FVector& Extent, const FQuat& Rotation, const FVector& Direction)
{
	return static_cast<float>(
		FMath::Abs(FVector::DotProduct(Rotation.GetAxisX(), Direction)) * Extent.X
		+ FMath::Abs(FVector::DotProduct(Rotation.GetAxisY(), Direction)) * Extent.Y
		+ FMath::Abs(FVector::DotProduct(Rotation.GetAxisZ(), Direction)) * Extent.Z);
}

float FWreckAirFallMath::GetFallSeconds(const float Height, const float VelocityZ, const float GravityZ)
{
	const float Gravity = FMath::Abs(GravityZ);
	if (Height <= 0.f || Gravity <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	return (VelocityZ + FMath::Sqrt(FMath::Square(VelocityZ) + Height * Gravity / WreckAirFallMathConstants::HalfOfSquare))
		/ Gravity;
}

float FWreckAirFallMath::LimitTumbleSpeed(const float WantedDegrees, const float FallSeconds, const float MaxTiltDegrees)
{
	if (FallSeconds <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	return FMath::Min(WantedDegrees, MaxTiltDegrees / FallSeconds);
}

void FWreckAirFallMath::StepFall(FWreckAirFallState& State, const float DeltaSeconds, const float GravityZ)
{
	State.ElapsedSeconds += DeltaSeconds;
	State.Centre += State.Velocity * DeltaSeconds;
	State.Centre.Z += WreckAirFallMathConstants::HalfOfSquare * GravityZ * FMath::Square(DeltaSeconds);
	State.Velocity.Z += GravityZ * DeltaSeconds;
	const double TumbleSpeed = State.TumbleDegrees.Size();
	if (TumbleSpeed <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FQuat Turn(State.TumbleDegrees / TumbleSpeed, FMath::DegreesToRadians(TumbleSpeed * DeltaSeconds));
	State.Rotation = (Turn * State.Rotation).GetNormalized();
}

bool FWreckAirFallMath::GetIsTouchingGround(const FWreckAirFallState& State, const FVector& Extent,
                                            const FWreckAirFallGround& Ground)
{
	const FVector Normal = WreckAirFallMathHelpers::GetUsableNormal(Ground.Normal);
	return FVector::DotProduct(State.Centre - Ground.Point, Normal) <= GetReach(Extent, State.Rotation, Normal);
}

void FWreckAirFallMath::PlaceOnGround(FWreckAirFallState& State, const FVector& Extent,
                                      const FWreckAirFallGround& Ground, const float SinkCm)
{
	const FVector Normal = WreckAirFallMathHelpers::GetUsableNormal(Ground.Normal);
	const double HeightAlongNormal = GetReach(Extent, State.Rotation, Normal) - SinkCm;
	// The plane height at the centre's own column, so the wreck does not slide sideways on a slope.
	const FVector FromPoint(State.Centre.X - Ground.Point.X, State.Centre.Y - Ground.Point.Y, 0.0);
	State.Centre.Z = Ground.Point.Z + (HeightAlongNormal - FVector::DotProduct(FromPoint, Normal)) / Normal.Z;
}

FQuat FWreckAirFallMath::GetRestRotation(const FQuat& Rotation, const FVector& GroundNormal)
{
	return FRotationMatrix::MakeFromZX(WreckAirFallMathHelpers::GetUsableNormal(GroundNormal),
	                                   Rotation.GetAxisX()).ToQuat();
}

float FWreckAirFallMath::GetSettleAlpha(const float ElapsedSeconds, const float SettleSeconds)
{
	if (SettleSeconds <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}
	return FMath::Square(FMath::Clamp(ElapsedSeconds / SettleSeconds, 0.f, 1.f));
}

FVector FWreckAirFallMath::GetActorLocation(const FWreckAirFallState& State, const FWreckAirFallBody& Body)
{
	return State.Centre - State.Rotation.RotateVector(Body.LocalCentre);
}
