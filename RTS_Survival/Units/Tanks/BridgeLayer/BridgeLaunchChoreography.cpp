// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BridgeLaunchChoreography.h"

#include "BridgeLayerTypes.h"

namespace BridgeLaunchTimes
{
	constexpr float ArmUpStart = 0.f;
	constexpr float ArmUpEnd = 1.f;
	constexpr float SlideStart = 0.8f;
	constexpr float SlideEnd = 3.9f;
	constexpr float NoseUpStart = 3.7f;
	constexpr float NoseUpEnd = 4.7f;
	constexpr float NoseDownStart = 5.6f;
	constexpr float NoseDownEnd = 7.5f;
	constexpr float BarsStart = 4.f;
	constexpr float BarsEnd = 5.f;
	constexpr float ArmDownStart = 4.7f;
	constexpr float ArmDownEnd = 7.5f;
	constexpr float NoseUpDegrees = 8.f;
	constexpr float GroundBlendStart = 5.6f;
	constexpr float GroundBlendEnd = 7.5f;
}

float FBridgeLaunchChoreography::SmoothRange(const float Value, const float Start, const float End)
{
	const float Alpha = FMath::Clamp((Value - Start) / (End - Start), 0.f, 1.f);
	return Alpha * Alpha * (3.f - 2.f * Alpha);
}

FVector FBridgeLaunchChoreography::GetHeadLocation(const float ArmPitch)
{
	const float Radians = FMath::DegreesToRadians(ArmPitch);
	return FVector(AssaultBridgeShape::HingeX + AssaultBridgeShape::ArmLength * FMath::Cos(Radians), 0.f,
	               AssaultBridgeShape::HingeZ + AssaultBridgeShape::ArmLength * FMath::Sin(Radians));
}

FVector FBridgeLaunchChoreography::GetRamEyeLocation(const float ArmPitch)
{
	const float Radians = FMath::DegreesToRadians(ArmPitch);
	const float Along = AssaultBridgeShape::ArmLength * AssaultBridgeShape::RamEyeShare;
	const float Across = AssaultBridgeShape::RamEyeOffset;
	return FVector(AssaultBridgeShape::HingeX + Along * FMath::Cos(Radians) - Across * FMath::Sin(Radians), 0.f,
	               AssaultBridgeShape::HingeZ + Along * FMath::Sin(Radians) + Across * FMath::Cos(Radians));
}

void FBridgeLaunchChoreography::PlaceBridgeOnHead(FBridgeLaunchPose& Pose, const float PitchDegrees)
{
	Pose.BridgeRotation = FRotator(PitchDegrees, 0.f, 0.f);
	const FVector HeadInBridge(AssaultBridgeShape::HeadX, 0.f, AssaultBridgeShape::HeadZ);
	Pose.BridgeLocation = GetHeadLocation(Pose.ArmPitch) - Pose.BridgeRotation.RotateVector(HeadInBridge);
}

FBridgeLaunchPose FBridgeLaunchChoreography::Evaluate(const float Seconds)
{
	using namespace BridgeLaunchTimes;
	using namespace AssaultBridgeShape;

	FBridgeLaunchPose Pose;
	Pose.ArmPitch = ArmTravelDegrees
		+ (ArmUpDegrees - ArmTravelDegrees) * SmoothRange(Seconds, ArmUpStart, ArmUpEnd)
		+ (ArmDownDegrees - ArmUpDegrees) * SmoothRange(Seconds, ArmDownStart, ArmDownEnd);
	Pose.BarYaw = BarYawAcross * SmoothRange(Seconds, BarsStart, BarsEnd);

	const float Slide = SmoothRange(Seconds, SlideStart, SlideEnd);
	const float Pitch = NoseUpDegrees * SmoothRange(Seconds, NoseUpStart, NoseUpEnd)
		* (1.f - SmoothRange(Seconds, NoseDownStart, NoseDownEnd));
	const float SlideLength = GetHeadLocation(ArmUpDegrees).X - HeadX - StowedX;

	if (Slide < 1.f && Pitch <= 0.f)
	{
		Pose.BridgeLocation = FVector(StowedX + SlideLength * Slide, 0.f, StowedZ);
		return Pose;
	}
	PlaceBridgeOnHead(Pose, Pitch);
	Pose.BridgeLocation.X -= (1.f - Slide) * SlideLength;
	return Pose;
}

void FBridgeLaunchChoreography::BlendToGround(FBridgeLaunchPose& Pose, const float Seconds,
                                              const FTransform& GroundPose)
{
	const float Alpha = SmoothRange(Seconds, BridgeLaunchTimes::GroundBlendStart, BridgeLaunchTimes::GroundBlendEnd);
	if (Alpha <= 0.f)
	{
		return;
	}
	Pose.BridgeLocation = FMath::Lerp(Pose.BridgeLocation, GroundPose.GetLocation(), Alpha);
	Pose.BridgeRotation = FQuat::Slerp(Pose.BridgeRotation.Quaternion(), GroundPose.GetRotation(), Alpha).Rotator();

	// The arm keeps its length and points at the head axis. On uneven banks the heads end a little off the rail.
	const FVector Head = Pose.BridgeLocation + Pose.BridgeRotation.RotateVector(
		FVector(AssaultBridgeShape::HeadX, 0.f, AssaultBridgeShape::HeadZ));
	Pose.ArmPitch = FMath::RadiansToDegrees(FMath::Atan2(Head.Z - AssaultBridgeShape::HingeZ,
	                                                     Head.X - AssaultBridgeShape::HingeX));
}

FBridgeLaunchPose FBridgeLaunchChoreography::EvaluateArmOnly(const float ArmPitch)
{
	FBridgeLaunchPose Pose;
	Pose.ArmPitch = ArmPitch;
	return Pose;
}
