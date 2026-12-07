// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ParachuteJumperProxy.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SoldierLookCopy.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

AParachuteJumperProxy::AParachuteJumperProxy()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_Root);
	M_BodyMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BodyMesh"));
	M_BodyMesh->SetupAttachment(M_Root);
	M_BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_BodyMesh->SetCanEverAffectNavigation(false);
	M_BodyMesh->SetGenerateOverlapEvents(false);
	// The proxy is only seen while it falls; keep the pose running even before it was first rendered.
	M_BodyMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

AParachuteJumperProxy* AParachuteJumperProxy::SpawnForSquadUnit(
	ASquadUnit* SquadUnit,
	UStaticMesh* ParachuteMesh,
	UAnimMontage* ParachuteMontage,
	const FVector& SpawnLocation,
	const float Yaw)
{
	if (not IsValid(SquadUnit) || not IsValid(SquadUnit->GetMesh()) || not IsValid(SquadUnit->GetWorld()))
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AParachuteJumperProxy* Proxy = SquadUnit->GetWorld()->SpawnActor<AParachuteJumperProxy>(
		SpawnLocation, FRotator(0.0f, Yaw, 0.0f), SpawnParameters);
	if (not IsValid(Proxy))
	{
		return nullptr;
	}
	FSoldierLookCopy::CopyBody(*Proxy->M_BodyMesh, *SquadUnit->GetMesh());
	FSoldierLookCopy::CopyAttachedMeshes(*Proxy, *Proxy->M_BodyMesh, *SquadUnit, true);
	Proxy->AttachParachute(ParachuteMesh);
	Proxy->PlayHangAnimation(ParachuteMontage);
	return Proxy;
}

void AParachuteJumperProxy::AttachParachute(UStaticMesh* ParachuteMesh)
{
	if (not IsValid(ParachuteMesh))
	{
		return;
	}
	// Same as a jumping soldier: the parachute is authored in the soldier mesh's space.
	UStaticMeshComponent* Parachute = NewObject<UStaticMeshComponent>(this);
	Parachute->SetStaticMesh(ParachuteMesh);
	Parachute->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Parachute->SetCanEverAffectNavigation(false);
	Parachute->SetupAttachment(M_BodyMesh);
	Parachute->RegisterComponent();
}

void AParachuteJumperProxy::PlayHangAnimation(const UAnimMontage* ParachuteMontage)
{
	if (not IsValid(ParachuteMontage) || ParachuteMontage->SlotAnimTracks.IsEmpty())
	{
		return;
	}
	const TArray<FAnimSegment>& Segments = ParachuteMontage->SlotAnimTracks[0].AnimTrack.AnimSegments;
	if (Segments.IsEmpty())
	{
		return;
	}
	UAnimSequenceBase* HangAnimation = Segments[0].GetAnimReference();
	if (not IsValid(HangAnimation))
	{
		return;
	}
	M_BodyMesh->PlayAnimation(HangAnimation, true);
}
