// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "TowedCarriageComponent.h"

class USkeletalMesh;

/** @brief Lets the animation graph of a gun pose everything, and then turns and lifts the wheels of its carriage. */
class FTeamWeaponAnimProxy : public FAnimInstanceProxy
{
public:
	explicit FTeamWeaponAnimProxy(UAnimInstance* Instance);

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	struct FWheel
	{
		int32 BoneIndex = INDEX_NONE;
		// Both in the space of the bone, so that a wheel that a pack or deploy moves still turns about its own middle.
		FVector CentreInBone = FVector::ZeroVector;
		FVector AxleInBone = FVector::RightVector;
		FTowedWheelState State;
	};

	TArray<FWheel> M_Wheels;
	TWeakObjectPtr<const USkeletalMesh> M_WheelsMesh;

	void InitWheels(const USkeletalMesh& SkeletalMesh, const FTowedCarriageLayout& Layout);
	static void PoseWheel(const FWheel& Wheel, FCompactPose& Pose);
};
