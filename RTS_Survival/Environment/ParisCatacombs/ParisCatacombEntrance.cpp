// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ParisCatacombEntrance.h"

#include "NiagaraFunctionLibrary.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavAreas/NavArea_Null.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"

namespace ParisCatacombEntranceConstants
{
	// Three boxes turned 60 degrees apart make a hexagon that covers the pit in the landscape (radius 580).
	const FVector NavBlockExtent(610.f, 352.f, 200.f);
	constexpr float NavBlockYawStep = 60.f;
	constexpr float SoundVolume = 1.f;
	constexpr float SoundPitch = 1.f;
	constexpr float SoundStartTime = 0.f;
}

AParisCatacombEntrance::AParisCatacombEntrance(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;

	EntranceRoot = CreateDefaultSubobject<USceneComponent>(TEXT("EntranceRoot"));
	SetRootComponent(EntranceRoot);

	SealedMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SealedMesh"));
	SealedMesh->SetupAttachment(EntranceRoot);
	SealedMesh->SetCanEverAffectNavigation(false);

	BurstMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BurstMesh"));
	BurstMesh->SetupAttachment(EntranceRoot);
	BurstMesh->SetCanEverAffectNavigation(false);

	NestAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("NestAnchor"));
	NestAnchor->SetupAttachment(EntranceRoot);

	NavBlockA = CreateNavBlock(TEXT("NavBlockA"), 0.f);
	NavBlockB = CreateNavBlock(TEXT("NavBlockB"), ParisCatacombEntranceConstants::NavBlockYawStep);
	NavBlockC = CreateNavBlock(TEXT("NavBlockC"), ParisCatacombEntranceConstants::NavBlockYawStep * 2.f);
}

UBoxComponent* AParisCatacombEntrance::CreateNavBlock(const FName& BlockName, const float Yaw)
{
	UBoxComponent* const NavBlock = CreateDefaultSubobject<UBoxComponent>(BlockName);
	NavBlock->SetupAttachment(EntranceRoot);
	NavBlock->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	NavBlock->SetBoxExtent(ParisCatacombEntranceConstants::NavBlockExtent);
	NavBlock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavBlock->SetGenerateOverlapEvents(false);
	NavBlock->SetHiddenInGame(true);
	NavBlock->bDynamicObstacle = true;
	NavBlock->SetAreaClassOverride(UNavArea_Null::StaticClass());
	return NavBlock;
}

void AParisCatacombEntrance::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (not bM_IsStateRequested)
	{
		bM_IsBurst = bStartsBurst;
	}
	ApplyState();
}

void AParisCatacombEntrance::BeginPlay()
{
	Super::BeginPlay();
	if (not bM_IsStateRequested)
	{
		bM_IsBurst = bStartsBurst;
	}
	BeginPlay_SetupCollision();
	ApplyState();
}

void AParisCatacombEntrance::SetBurst(const bool bBurst)
{
	bM_IsStateRequested = true;
	if (bM_IsBurst == bBurst)
	{
		return;
	}
	bM_IsBurst = bBurst;
	ApplyState();
	if (bM_IsBurst && HasActorBegunPlay())
	{
		PlayBurstEffects();
	}
}

FTransform AParisCatacombEntrance::GetNestTransform() const
{
	return IsValid(NestAnchor) ? NestAnchor->GetComponentTransform() : GetActorTransform();
}

void AParisCatacombEntrance::BeginPlay_SetupCollision() const
{
	for (UStaticMeshComponent* const Mesh : {SealedMesh.Get(), BurstMesh.Get()})
	{
		constexpr bool bOverlapTanks = false;
		FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision(Mesh, bOverlapTanks);
		// The entrance is no target: clicks must reach the nest and the ground.
		Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	}
}

void AParisCatacombEntrance::ApplyState() const
{
	SealedMesh->SetVisibility(not bM_IsBurst);
	SealedMesh->SetCollisionEnabled(bM_IsBurst ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	BurstMesh->SetVisibility(bM_IsBurst);
	BurstMesh->SetCollisionEnabled(bM_IsBurst ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void AParisCatacombEntrance::PlayBurstEffects() const
{
	const FVector BurstLocation = GetNestTransform().GetLocation();
	if (IsValid(BurstEffects.Effect))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, BurstEffects.Effect, BurstLocation,
		                                               FRotator::ZeroRotator, FVector(BurstEffects.EffectScale));
	}
	if (IsValid(BurstEffects.Sound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, BurstEffects.Sound, BurstLocation, FRotator::ZeroRotator,
		                                      ParisCatacombEntranceConstants::SoundVolume,
		                                      ParisCatacombEntranceConstants::SoundPitch,
		                                      ParisCatacombEntranceConstants::SoundStartTime,
		                                      BurstEffects.SoundAttenuation, BurstEffects.SoundConcurrency);
	}
}
