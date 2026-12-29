// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TeamWeaponAnimProxy.h"

#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponAnimationInstance.h"

FTeamWeaponAnimProxy::FTeamWeaponAnimProxy(UAnimInstance* Instance)
	: FAnimInstanceProxy(Instance)
{
}

void FTeamWeaponAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UTowedCarriageComponent* const Carriage = CastChecked<UTeamWeaponAnimationInstance>(InAnimInstance)->GetCarriage();
	const USkeletalMeshComponent* const Mesh = InAnimInstance->GetSkelMeshComponent();
	const USkeletalMesh* const SkeletalMesh = IsValid(Mesh) ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (not IsValid(Carriage) || not IsValid(SkeletalMesh) || not UTowedCarriageComponent::GetIsSwitchedOn())
	{
		M_Wheels.Reset();
		M_WheelsMesh.Reset();
		return;
	}
	if (M_WheelsMesh != SkeletalMesh)
	{
		InitWheels(*SkeletalMesh, Carriage->GetMeshLayout());
		M_WheelsMesh = SkeletalMesh;
	}
	const TConstArrayView<FTowedWheelState> States = Carriage->GetWheelStates();
	for (int32 WheelIndex = 0; WheelIndex < FMath::Min(M_Wheels.Num(), States.Num()); ++WheelIndex)
	{
		M_Wheels[WheelIndex].State = States[WheelIndex];
	}
}

void FTeamWeaponAnimProxy::InitWheels(const USkeletalMesh& SkeletalMesh, const FTowedCarriageLayout& Layout)
{
	M_Wheels.Reset();
	const FReferenceSkeleton& RefSkeleton = SkeletalMesh.GetRefSkeleton();
	for (const FTowedCarriageAxle& Axle : Layout.Axles)
	{
		for (const bool bIsLeft : {true, false})
		{
			FWheel& Wheel = M_Wheels.AddDefaulted_GetRef();
			Wheel.BoneIndex = RefSkeleton.FindBoneIndex(bIsLeft ? Axle.LeftBone : Axle.RightBone);
			if (Wheel.BoneIndex == INDEX_NONE)
			{
				continue;
			}
			const FTransform& Bone = bIsLeft ? Axle.LeftBonePose : Axle.RightBonePose;
			Wheel.CentreInBone = Bone.InverseTransformPosition(bIsLeft ? Axle.LeftCentre : Axle.RightCentre);
			Wheel.AxleInBone = Bone.GetRotation().UnrotateVector(FVector::RightVector);
		}
	}
}

bool FTeamWeaponAnimProxy::Evaluate(FPoseContext& Output)
{
	if (M_Wheels.IsEmpty())
	{
		return false;
	}
	EvaluateAnimationNode(Output);
	for (const FWheel& Wheel : M_Wheels)
	{
		PoseWheel(Wheel, Output.Pose);
	}
	return true;
}

void FTeamWeaponAnimProxy::PoseWheel(const FWheel& Wheel, FCompactPose& Pose)
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const FCompactPoseBoneIndex BoneIndex = Wheel.BoneIndex == INDEX_NONE
		? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Wheel.BoneIndex));
	if (BoneIndex == INDEX_NONE)
	{
		return;
	}
	FTransform Parent = FTransform::Identity;
	for (FCompactPoseBoneIndex Ancestor = Bones.GetParentBoneIndex(BoneIndex); Ancestor != INDEX_NONE;
		Ancestor = Bones.GetParentBoneIndex(Ancestor))
	{
		Parent = Parent * Pose[Ancestor];
	}
	FTransform Posed = Pose[BoneIndex] * Parent;
	const FVector Centre = Posed.TransformPosition(Wheel.CentreInBone);
	const FVector Axle = Posed.GetRotation().RotateVector(Wheel.AxleInBone);
	const FQuat Turn = FQuat(FVector::UpVector, Wheel.State.SteerAngle) *
		FQuat(Axle, FMath::Fmod(Wheel.State.RollAngle, UE_DOUBLE_TWO_PI));
	Posed.SetLocation(Centre + Turn.RotateVector(Posed.GetLocation() - Centre) + FVector(0.0, 0.0, Wheel.State.Deflection));
	Posed.SetRotation(Turn * Posed.GetRotation());
	Pose[BoneIndex] = Posed.GetRelativeTransform(Parent);
}
