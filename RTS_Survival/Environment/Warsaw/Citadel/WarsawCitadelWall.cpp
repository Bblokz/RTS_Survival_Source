// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawCitadelWall.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"

AWarsawCitadelWall::AWarsawCitadelWall(const FObjectInitializer& ObjectInitializer)
	: ADestructableEnvActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;

	WallRoot = CreateDefaultSubobject<USceneComponent>(TEXT("WallRoot"));
	SetRootComponent(WallRoot);
	StaticMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StaticMesh"));
	StaticMesh->SetupAttachment(WallRoot);
	// The NavBlock boxes of the Blueprint do this; they overlap at the joints, the meshes only touch.
	StaticMesh->SetCanEverAffectNavigation(false);
}

void AWarsawCitadelWall::BeginPlay()
{
	Super::BeginPlay();
	constexpr bool bOverlapTanks = false;
	FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision(StaticMesh, bOverlapTanks);
	KeepHolesAtZeroHealth(*this);
}

void AWarsawCitadelWall::KeepHolesAtZeroHealth(const ADestructableEnvActor& Wall)
{
	TInlineComponentArray<UWallHoleDamageComponent*> HoleComponents(&Wall);
	for (UWallHoleDamageComponent* const HoleComponent : HoleComponents)
	{
		constexpr bool bKeep = true;
		HoleComponent->SetKeepDamageOnOwnerDeath(bKeep);
	}
}
