// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FrontPartMotion.h"

#include "CollisionQueryParams.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace FrontPartStatics
{
	// Slower than this the vehicle counts as standing; physics never rests completely.
	constexpr float StandingSpeed = 15.f;
	constexpr float TurnOnSpotSpeed = 60.f;
	constexpr float TurnOnSpotYawPerSecond = 8.f;
	constexpr double GroundTraceUp = 150.0;
	constexpr double GroundTraceDown = 200.0;
}

void FFrontPartTravel::Start(const AActor& Vehicle)
{
	M_PreviousLocation = Vehicle.GetActorLocation();
	M_PreviousYaw = static_cast<float>(Vehicle.GetActorRotation().Yaw);
	ForwardSpeed = 0.f;
	YawPerSecond = 0.f;
}

void FFrontPartTravel::Update(const AActor& Vehicle, const float DeltaTime)
{
	const FVector Location = Vehicle.GetActorLocation();
	const float Yaw = static_cast<float>(Vehicle.GetActorRotation().Yaw);
	ForwardSpeed = static_cast<float>(
		FVector::DotProduct(Location - M_PreviousLocation, Vehicle.GetActorForwardVector())) / DeltaTime;
	YawPerSecond = FMath::Abs(FMath::FindDeltaAngleDegrees(M_PreviousYaw, Yaw)) / DeltaTime;
	M_PreviousLocation = Location;
	M_PreviousYaw = Yaw;
}

bool RTSFrontParts::GetIsForcedUp(const bool bWasForcedUp, const float ForwardSpeed, const float YawPerSecond)
{
	const bool bIsReversing = ForwardSpeed < -FrontPartStatics::StandingSpeed;
	const bool bIsTurningOnSpot = FMath::Abs(ForwardSpeed) < FrontPartStatics::TurnOnSpotSpeed
		&& YawPerSecond > FrontPartStatics::TurnOnSpotYawPerSecond;
	if (bIsReversing || bIsTurningOnSpot)
	{
		return true;
	}
	return bWasForcedUp && ForwardSpeed <= FrontPartStatics::StandingSpeed;
}

float RTSFrontParts::GetArmDegrees(const FVector2D& HingeToPoint, const double HeightChange)
{
	const double ArmLength = FMath::Max(HingeToPoint.Size(), 1.0);
	const double SineOfWanted = FMath::Clamp((HingeToPoint.Y + HeightChange) / ArmLength, -1.0, 1.0);
	return static_cast<float>(FMath::RadiansToDegrees(
		FMath::Asin(SineOfWanted) - FMath::Atan2(HingeToPoint.Y, HingeToPoint.X)));
}

FTransform RTSFrontParts::GetVehicleSpace(const AActor& Vehicle)
{
	return FTransform(Vehicle.GetActorQuat(), Vehicle.GetActorLocation());
}

bool RTSFrontParts::TryGetGroundHeight(const AActor& Vehicle, const FVector& RestPoint, double& OutHeight)
{
	const UWorld* const World = Vehicle.GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FTransform VehicleSpace = GetVehicleSpace(Vehicle);
	const FVector WorldPoint = VehicleSpace.TransformPosition(RestPoint);
	const FVector Up = VehicleSpace.GetUnitAxis(EAxis::Z);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(FrontPartGround), false, &Vehicle);
	FHitResult Hit;
	if (not World->LineTraceSingleByObjectType(
		Hit, WorldPoint + Up * FrontPartStatics::GroundTraceUp, WorldPoint - Up * FrontPartStatics::GroundTraceDown,
		FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return false;
	}
	OutHeight = FVector::DotProduct(Hit.ImpactPoint - WorldPoint, Up);
	return true;
}

void RTSFrontParts::AimCylinder(const AActor& Vehicle, USceneComponent* const Barrel, USceneComponent* const Rod)
{
	// Cylinders are optional, so no error report.
	if (not IsValid(Barrel) || not IsValid(Rod))
	{
		return;
	}
	const FTransform VehicleSpace = GetVehicleSpace(Vehicle);
	const FVector FootToEye = VehicleSpace.InverseTransformVectorNoScale(
		Rod->GetComponentLocation() - Barrel->GetComponentLocation());
	const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(FootToEye.Z, FootToEye.X));
	const FQuat Aim = VehicleSpace.GetRotation() * FRotator(Pitch, 0.0, 0.0).Quaternion();
	Barrel->SetWorldRotation(Aim);
	Rod->SetWorldRotation(Aim);
}

USceneComponent* RTSFrontParts::FindPart(const AActor& Vehicle, const FName Tag, FString& InOutMissing)
{
	if (Tag.IsNone())
	{
		return nullptr;
	}
	USceneComponent* const Part = Vehicle.FindComponentByTag<USceneComponent>(Tag);
	if (not IsValid(Part))
	{
		InOutMissing += TEXT(" ") + Tag.ToString();
	}
	return Part;
}
