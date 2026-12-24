// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderDoodadActors.h"

#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "NavAreas/NavArea_Null.h"
#include "NavModifierComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderDoodadLook.h"
#include "WorldBuilderDoodads.h"

AWorldBuilderDoodadMesh::AWorldBuilderDoodadMesh()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* const Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
	M_Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	M_Mesh->SetupAttachment(Root);
	M_Mesh->SetMobility(EComponentMobility::Static);
	M_Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Mesh->SetCanEverAffectNavigation(false);
	// Craters and placed decals lie on the ground, not on what stands there.
	M_Mesh->SetReceivesDecals(false);
	M_NavBlocker = CreateDefaultSubobject<UNavModifierComponent>(TEXT("NavBlocker"));
	M_NavBlocker->AreaClass = UNavArea_Null::StaticClass();
	M_NavBlocker->bAutoRegister = false;
}

void AWorldBuilderDoodadMesh::Init(const FWorldBuilderDoodadLook& Look)
{
	// A static component takes a new mesh and place only while it is not in the world.
	M_Mesh->UnregisterComponent();
	M_Mesh->SetStaticMesh(Look.Mesh.LoadSynchronous());
	M_Mesh->SetRelativeLocation(Look.MeshOffsetCm);
	if (Look.bBlocksUnits)
	{
		BlockUnits();
	}
	M_Mesh->RegisterComponent();
	if (Look.bBlocksUnits)
	{
		// Reads the shapes of the mesh, so it comes after it.
		M_NavBlocker->RegisterComponent();
	}
}

void AWorldBuilderDoodadMesh::BlockUnits()
{
	// Nothing can destroy it, so units would keep firing at a target behind it if it stopped shots.
	constexpr bool bBlocksWeapons = false;
	FRTS_CollisionSetup::SetupObstacleCollision(M_Mesh, bBlocksWeapons);
	// Only then does the navmesh blocker look at this mesh.
	M_Mesh->SetCanEverAffectNavigation(true);
}

AWorldBuilderDoodadDecal::AWorldBuilderDoodadDecal()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* const Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
	M_Decal = CreateDefaultSubobject<UDecalComponent>(TEXT("Decal"));
	M_Decal->SetupAttachment(Root);
	M_Decal->SetMobility(EComponentMobility::Static);
}

void AWorldBuilderDoodadDecal::Init(const FWorldBuilderDoodadLook& Look, const int32 ObjectKey)
{
	M_Decal->UnregisterComponent();
	WorldBuilderDoodads::SetupDecal(*M_Decal, Look);
	M_Decal->SetSortOrder(WorldBuilderDoodads::GetSortOrder(ObjectKey));
	M_Decal->SetRelativeTransform(WorldBuilderDoodads::GetDecalTransform(Look));
	M_Decal->RegisterComponent();
}
