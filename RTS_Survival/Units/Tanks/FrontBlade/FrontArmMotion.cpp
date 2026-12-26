// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FrontArmMotion.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace FrontArmMotionStatics
{
	constexpr float GroundTraceInterval = 0.1f;
}

bool FFrontArmMotion::Init(const AActor& Vehicle, const FFrontArmSettings& Settings)
{
	FString Missing;
	M_Arms = RTSFrontParts::FindPart(Vehicle, Settings.ArmsTag, Missing);
	M_RamBarrel = RTSFrontParts::FindPart(Vehicle, Settings.RamBarrelTag, Missing);
	M_RamRod = RTSFrontParts::FindPart(Vehicle, Settings.RamRodTag, Missing);
	if (not IsValid(M_Arms) || not Missing.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Front blade: " + Vehicle.GetName()
			+ " needs arms, and has no components with these tags:" + Missing);
	}
	if (not IsValid(M_Arms))
	{
		return false;
	}
	M_ArmsRestRotation = M_Arms->GetRelativeRotation().Quaternion();
	const FVector HingeToEdge = Settings.EdgeLocation
		- RTSFrontParts::GetVehicleSpace(Vehicle).InverseTransformPosition(M_Arms->GetComponentLocation());
	M_HingeToEdge = FVector2D(HingeToEdge.X, HingeToEdge.Z);
	M_Travel.Start(Vehicle);
	// Vehicles start with the part up, ready to drive.
	M_ArmDegrees = Settings.MaxRaise;
	M_WantedArmDegrees = Settings.MaxRaise;
	ApplyArms(Vehicle);
	return true;
}

void FFrontArmMotion::Tick(const AActor& Vehicle, const FFrontArmSettings& Settings, const float DeltaTime,
                           const bool bWantsDown)
{
	if (DeltaTime <= UE_KINDA_SMALL_NUMBER || not IsValid(M_Arms))
	{
		return;
	}
	M_Travel.Update(Vehicle, DeltaTime);
	bM_IsForcedUp = RTSFrontParts::GetIsForcedUp(bM_IsForcedUp, M_Travel.ForwardSpeed, M_Travel.YawPerSecond);
	M_SecondsToNextGroundTrace -= DeltaTime;
	if (not bWantsDown || bM_IsForcedUp)
	{
		M_WantedArmDegrees = Settings.MaxRaise;
		// Looks for the ground at once when it may come down again.
		M_SecondsToNextGroundTrace = 0.f;
	}
	else if (M_SecondsToNextGroundTrace <= 0.f)
	{
		M_SecondsToNextGroundTrace = FrontArmMotionStatics::GroundTraceInterval;
		M_WantedArmDegrees = GetGroundArmDegrees(Vehicle, Settings);
	}
	M_ArmDegrees = FMath::FInterpConstantTo(M_ArmDegrees, M_WantedArmDegrees, DeltaTime, Settings.DegreesPerSecond);
	ApplyArms(Vehicle);
}

bool FFrontArmMotion::GetIsOnGround(const FFrontArmSettings& Settings) const
{
	return IsValid(M_Arms) && M_ArmDegrees <= Settings.GetHighestDownDegrees() + UE_KINDA_SMALL_NUMBER;
}

float FFrontArmMotion::GetGroundArmDegrees(const AActor& Vehicle, const FFrontArmSettings& Settings) const
{
	double GroundHeight = 0.0;
	if (not RTSFrontParts::TryGetGroundHeight(Vehicle, Settings.EdgeLocation, GroundHeight))
	{
		return 0.f;
	}
	return FMath::Clamp(RTSFrontParts::GetArmDegrees(M_HingeToEdge, GroundHeight + Settings.GroundClearance),
	                    -Settings.MaxDroop, Settings.GetHighestDownDegrees());
}

void FFrontArmMotion::ApplyArms(const AActor& Vehicle) const
{
	M_Arms->SetRelativeRotation(M_ArmsRestRotation * FRotator(M_ArmDegrees, 0.f, 0.f).Quaternion());
	RTSFrontParts::AimCylinder(Vehicle, M_RamBarrel, M_RamRod);
}
