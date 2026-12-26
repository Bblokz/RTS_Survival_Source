// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawVaultBase.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AWarsawVaultBase::AWarsawVaultBase(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	VaultRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VaultRoot"));
	SetRootComponent(VaultRoot);
	VaultMesh = FWarsawVaultProps::CreateMesh(*this, VaultRoot, TEXT("VaultMesh"));
	FWarsawVaultProps::CreateNavBoxes(*this, VaultRoot, NavBoxes);
}

void AWarsawVaultBase::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	VaultMesh->SetStaticMesh(VaultAsset);
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
}

void AWarsawVaultBase::BeginPlay()
{
	Super::BeginPlay();
	FWarsawVaultProps::SetupBlockerCollision(VaultMesh);
}
