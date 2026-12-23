// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Pose of all moving launch parts in vehicle space; pitch in degrees, nose up positive (as FRotator). */
struct FBridgeLaunchPose
{
	FVector BridgeLocation = FVector::ZeroVector;
	FRotator BridgeRotation = FRotator::ZeroRotator;
	float ArmPitch = 0.f;
	float BarYaw = 0.f;
};

/**
 * @brief The launch as pure maths, the same numbers as scripts/steg_lib.py, so host, guest and pictures agree.
 * Picking up plays the same curve backwards.
 * @note Checked in Blender every 0.2 s: no part touches another on flat ground.
 */
struct FBridgeLaunchChoreography
{
	/** @param Seconds 0 = carried, LaunchSeconds = lying on flat ground in front of the vehicle. */
	static FBridgeLaunchPose Evaluate(float Seconds);

	/**
	 * @brief Bends the end of the launch from flat ground to the real banks, and turns the arm after the bridge.
	 * @param Pose Pose for flat ground; changed in place.
	 * @param Seconds Launch time of the pose.
	 * @param GroundPose Final bridge pose in vehicle space.
	 */
	static void BlendToGround(FBridgeLaunchPose& Pose, float Seconds, const FTransform& GroundPose);

	static FBridgeLaunchPose EvaluateArmOnly(float ArmPitch);
	static FVector GetHeadLocation(float ArmPitch);
	static FVector GetRamEyeLocation(float ArmPitch);
	static float SmoothRange(float Value, float Start, float End);

private:
	static void PlaceBridgeOnHead(FBridgeLaunchPose& Pose, float PitchDegrees);
};
