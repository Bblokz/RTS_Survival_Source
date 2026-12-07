// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CrewEscapeProxy.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SoldierLookCopy.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

ACrewEscapeProxy::ACrewEscapeProxy()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_Root);
	M_BodyMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BodyMesh"));
	M_BodyMesh->SetupAttachment(M_Root);
	M_BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_BodyMesh->SetCanEverAffectNavigation(false);
	M_BodyMesh->SetGenerateOverlapEvents(false);
	M_BodyMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	// The subsystem sets the clip time every frame; the pose must follow even before the proxy was first rendered.
	M_BodyMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

ACrewEscapeProxy* ACrewEscapeProxy::SpawnForSquadUnit(const ASquadUnit& SquadUnit, const FVector& FeetLocation,
                                                      const float FacingYaw)
{
	const USkeletalMeshComponent* SourceMesh = SquadUnit.GetMesh();
	UWorld* World = SquadUnit.GetWorld();
	if (not IsValid(SourceMesh) || not IsValid(World))
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACrewEscapeProxy* Proxy = World->SpawnActor<ACrewEscapeProxy>(FeetLocation, FRotator(0.f, FacingYaw, 0.f),
	                                                              SpawnParameters);
	if (not IsValid(Proxy))
	{
		return nullptr;
	}
	// The soldier's mesh is turned against his capsule (the infantry skeleton faces +Y); keep that turn so the proxy
	// faces its actor's forward like the soldier faces his.
	Proxy->M_MeshYawOffset = SourceMesh->GetRelativeRotation().Yaw;
	Proxy->M_BodyMesh->SetRelativeRotation(FRotator(0.f, Proxy->M_MeshYawOffset, 0.f));
	FSoldierLookCopy::CopyBody(*Proxy->M_BodyMesh, *SourceMesh);
	// Hands free while he climbs: his weapon shows again on the real soldier.
	FSoldierLookCopy::CopyAttachedMeshes(*Proxy, *Proxy->M_BodyMesh, SquadUnit, false);
	return Proxy;
}

void ACrewEscapeProxy::PlayClip(UAnimSequence* Clip, const bool bLoop)
{
	if (not IsValid(Clip))
	{
		return;
	}
	M_BodyMesh->PlayAnimation(Clip, bLoop);
	if (UAnimInstance* AnimInstance = M_BodyMesh->GetAnimInstance())
	{
		// Root motion is taken out of the pose (the root stays on the actor); the subsystem moves the actor instead.
		AnimInstance->SetRootMotionMode(ERootMotionMode::RootMotionFromEverything);
	}
	if (UAnimSingleNodeInstance* SingleNode = M_BodyMesh->GetSingleNodeInstance())
	{
		SingleNode->SetPlaying(false);
		SingleNode->SetPosition(0.f, false);
	}
}

void ACrewEscapeProxy::SetClipTime(const float ClipTime)
{
	UAnimSingleNodeInstance* SingleNode = M_BodyMesh->GetSingleNodeInstance();
	if (not IsValid(SingleNode))
	{
		return;
	}
	const UAnimSequenceBase* Clip = Cast<UAnimSequenceBase>(SingleNode->GetAnimationAsset());
	if (not IsValid(Clip))
	{
		return;
	}
	const float Length = Clip->GetPlayLength();
	const float Position = SingleNode->IsLooping() && Length > KINDA_SMALL_NUMBER
		                       ? FMath::Fmod(ClipTime, Length)
		                       : FMath::Clamp(ClipTime, 0.f, Length);
	SingleNode->SetPosition(Position, false);
}

void ACrewEscapeProxy::RefreshPose()
{
	if (not IsValid(M_BodyMesh))
	{
		return;
	}
	M_BodyMesh->TickAnimation(0.f, false);
	M_BodyMesh->RefreshBoneTransforms();
}
