// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCameraPawn.h"

#include "Camera/CameraComponent.h"

namespace WorldBuilderCameraConstants
{
	constexpr float MinDistance = 800.f;
	constexpr float MaxDistance = 60000.f;
	constexpr float ZoomStep = 0.85f;
	constexpr float ZoomSpeed = 12.f;
	constexpr float HeightSpeed = 6.f;
	constexpr double GroundClearance = 150.0;
	constexpr float MinPitch = -89.f;
	constexpr float MaxPitch = -12.f;
	// Screen heights per second, more or less: the speed follows the distance.
	constexpr float MoveSpeed = 1.1f;
}

AWorldBuilderCameraPawn::AWorldBuilderCameraPawn()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	SetRootComponent(M_Camera);
	M_Camera->bUsePawnControlRotation = false;
}

void AWorldBuilderCameraPawn::Move(const FVector2D& Direction, const float DeltaSeconds)
{
	const double Step = M_Distance * WorldBuilderCameraConstants::MoveSpeed * DeltaSeconds;
	LookAt(M_Focus + (Direction.SizeSquared() > 1.0 ? Direction.GetSafeNormal() : Direction).GetRotated(M_Yaw) * Step);
}

void AWorldBuilderCameraPawn::Drag(const FVector2D& GroundDelta)
{
	LookAt(M_Focus - GroundDelta);
}

void AWorldBuilderCameraPawn::Turn(const float DeltaYaw, const float DeltaPitch)
{
	using namespace WorldBuilderCameraConstants;
	M_Yaw = FRotator::NormalizeAxis(M_Yaw + DeltaYaw);
	M_Pitch = FMath::Clamp(M_Pitch + DeltaPitch, MinPitch, MaxPitch);
}

void AWorldBuilderCameraPawn::Zoom(const float Steps)
{
	using namespace WorldBuilderCameraConstants;
	M_TargetDistance = FMath::Clamp(M_TargetDistance * FMath::Pow(ZoomStep, Steps), MinDistance, MaxDistance);
}

void AWorldBuilderCameraPawn::LookAt(const FVector2D& Position)
{
	M_Focus.X = FMath::Clamp(Position.X, -M_HalfExtentCm, M_HalfExtentCm);
	M_Focus.Y = FMath::Clamp(Position.Y, -M_HalfExtentCm, M_HalfExtentCm);
}

FWorldBuilderView AWorldBuilderCameraPawn::GetView() const
{
	FWorldBuilderView View;
	View.Focus = M_Focus;
	View.Yaw = M_Yaw;
	View.Pitch = M_Pitch;
	View.DistanceCm = M_TargetDistance;
	return View;
}

void AWorldBuilderCameraPawn::SetView(const FWorldBuilderView& View)
{
	using namespace WorldBuilderCameraConstants;
	LookAt(View.Focus);
	M_Yaw = FRotator::NormalizeAxis(View.Yaw);
	M_Pitch = FMath::Clamp(View.Pitch, MinPitch, MaxPitch);
	M_TargetDistance = FMath::Clamp(View.DistanceCm, MinDistance, MaxDistance);
	M_Distance = M_TargetDistance;
}

void AWorldBuilderCameraPawn::SetLimits(const float HalfExtentCm)
{
	M_HalfExtentCm = HalfExtentCm;
	LookAt(M_Focus);
}

void AWorldBuilderCameraPawn::UpdateView(const TFunctionRef<float(const FVector&)> GetGroundZ, const float DeltaSeconds)
{
	using namespace WorldBuilderCameraConstants;
	M_Distance = FMath::FInterpTo(M_Distance, M_TargetDistance, DeltaSeconds, ZoomSpeed);
	M_FocusZ = FMath::FInterpTo(M_FocusZ, GetGroundZ(FVector(M_Focus, 0.0)), DeltaSeconds, HeightSpeed);
	const FRotator Rotation(M_Pitch, M_Yaw, 0.0);
	const FVector Focus(M_Focus, M_FocusZ);
	FVector Eye = Focus - Rotation.Vector() * M_Distance;
	Eye.Z = FMath::Max(Eye.Z, GetGroundZ(Eye) + GroundClearance);
	SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
}
