// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCarrierAnimProxy.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PDLegsAnimProxy.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDCarrierAnimProxyPrivate
{
	// It falls out of the bounds of the flying mesh and must not vanish at the edge of the screen.
	constexpr float DeadBoundsScale = 1.8f;
}

FPDCarrierAnimProxy::FPDCarrierAnimProxy(UAnimInstance* Instance)
	: FAnimInstanceProxy(Instance)
{
}

void FPDCarrierAnimProxy::InitBody(const USkeletalMeshComponent* const Mesh)
{
	const USkeletalMesh* const Asset = IsValid(Mesh) ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (not IsValid(Asset))
	{
		return;
	}
	FString Problem;
	M_Body.Init(FPDLegsAnimProxy::ReadBones(*Asset), Mesh->GetUniqueID(), Problem);
	M_WorldSeconds = -1.0;
	if (not Problem.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("The skeleton does not suit the Carrier: " + Problem +
			"\n Mesh: " + Asset->GetName() + "\n See FPDCarrierAnimProxy::InitBody");
	}
}

void FPDCarrierAnimProxy::StartDeath(USkeletalMeshComponent* const Mesh, const FVector& WorldPush)
{
	if (not IsValid(Mesh) || M_Body.GetIsDead())
	{
		return;
	}
	M_Body.StartDeath(WorldPush);
	Mesh->SetBoundsScale(PDCarrierAnimProxyPrivate::DeadBoundsScale);
}

void FPDCarrierAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const USkeletalMeshComponent* const Mesh = InAnimInstance->GetSkelMeshComponent();
	const UWorld* const World = InAnimInstance->GetWorld();
	if (not IsValid(Mesh) || not World)
	{
		return;
	}
	// World time, because a mesh that is far away skips updates.
	const double Now = World->GetTimeSeconds();
	M_PendingSeconds = M_WorldSeconds < 0.0 ? 0.0 : Now - M_WorldSeconds;
	M_WorldSeconds = Now;
	M_Place = Mesh->GetComponentTransform();
	const AActor* const Owner = Mesh->GetOwner();
	M_Velocity = IsValid(Owner) ? Owner->GetVelocity() : FVector::ZeroVector;
}

void FPDCarrierAnimProxy::Update(const float DeltaSeconds)
{
	FAnimInstanceProxy::Update(DeltaSeconds);
	M_Body.Update(M_Place, M_Velocity, M_PendingSeconds);
	M_PendingSeconds = 0.0;
}

bool FPDCarrierAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (not M_Body.GetIsReady())
	{
		return true;
	}
	const TArray<FTransform>& Pose = M_Body.GetPose();
	const FBoneContainer& Container = Output.Pose.GetBoneContainer();
	for (const FCompactPoseBoneIndex Index : Output.Pose.ForEachBoneIndex())
	{
		const int32 Bone = Container.MakeMeshPoseIndex(Index).GetInt();
		const int32 Parent = Pose.IsValidIndex(Bone) ? M_Body.GetBones()[Bone].Parent : INDEX_NONE;
		if (Parent != INDEX_NONE)
		{
			Output.Pose[Index] = Pose[Bone].GetRelativeTransform(Pose[Parent]);
		}
	}
	return true;
}
