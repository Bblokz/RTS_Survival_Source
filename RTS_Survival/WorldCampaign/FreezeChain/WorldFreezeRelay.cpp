// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldFreezeRelay.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AWorldFreezeRelay::AWorldFreezeRelay()
{
	PrimaryActorTick.bCanEverTick = false;

	M_RelayMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RelayMesh"));
	M_RelayMesh->SetMobility(EComponentMobility::Movable);
	M_RelayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_RelayMesh->SetCanEverAffectNavigation(false);
	SetRootComponent(M_RelayMesh);

	M_ClickSphere = CreateDefaultSubobject<USphereComponent>(TEXT("ClickSphere"));
	M_ClickSphere->SetupAttachment(M_RelayMesh);
	M_ClickSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	M_ClickSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	M_ClickSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	M_ClickSphere->SetCanEverAffectNavigation(false);
	M_ClickSphere->SetGenerateOverlapEvents(false);
}

void AWorldFreezeRelay::SetupRelay(const int32 RelaySlot, UStaticMesh* RelayMesh, const float MeshScale,
                                   const float ClickRadius)
{
	M_RelaySlot = RelaySlot;
	M_RelayMesh->SetStaticMesh(RelayMesh);
	M_RelayMesh->SetWorldScale3D(FVector(MeshScale));

	// Absolute scale: the sphere's size is given in world units and must not grow with the mesh.
	M_ClickSphere->SetUsingAbsoluteScale(true);
	M_ClickSphere->SetSphereRadius(ClickRadius);
	// Lifted by its radius so the sphere rests on the ground around the piece.
	M_ClickSphere->SetWorldLocation(GetActorLocation() + FVector(0.f, 0.f, ClickRadius));
}
