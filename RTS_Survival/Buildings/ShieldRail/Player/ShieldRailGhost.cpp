// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailGhost.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"

namespace ShieldRailGhostPrivate
{
	/** @return Where a component of a Blueprint stands in its actor. The root counts as the actor itself. */
	FTransform GetTransformInActor(const USceneComponent& Template, UBlueprintGeneratedClass& Class)
	{
		FTransform Transform = Template.GetRelativeTransform();
		const USimpleConstructionScript* Script = Class.SimpleConstructionScript;
		const USCS_Node* Node = nullptr;
		if (IsValid(Script))
		{
			for (const USCS_Node* Candidate : Script->GetAllNodes())
			{
				Node = Candidate->ComponentTemplate == &Template ||
					Candidate->GetActualComponentTemplate(&Class) == &Template ? Candidate : Node;
			}
		}
		while (Node != nullptr)
		{
			Node = Script->FindParentNode(const_cast<USCS_Node*>(Node));
			const USceneComponent* Parent =
				Node == nullptr ? nullptr : Cast<USceneComponent>(Node->GetActualComponentTemplate(&Class));
			const bool bIsRoot = Node != nullptr && Script->GetRootNodes().Contains(Node);
			if (IsValid(Parent) && not bIsRoot)
			{
				Transform *= Parent->GetRelativeTransform();
			}
		}
		return Transform;
	}
}

AShieldRailGhost::AShieldRailGhost()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	RootComponent->SetMobility(EComponentMobility::Movable);
	SetActorEnableCollision(false);
	SetCanBeDamaged(false);
}

void AShieldRailGhost::ShowClass(UClass* BuildingClass, UMaterialInterface* Material)
{
	for (UStaticMeshComponent* Mesh : M_Meshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	M_Meshes.Reset();
	UBlueprintGeneratedClass* Class = Cast<UBlueprintGeneratedClass>(BuildingClass);
	if (not IsValid(Class))
	{
		return;
	}
	AActor::ForEachComponentOfActorClassDefault<UStaticMeshComponent>(
		Class, [this, Class, Material](const UStaticMeshComponent* Template)
		{
			const bool bIsShown = IsValid(Template->GetStaticMesh()) && Template->GetVisibleFlag() &&
				not Template->bHiddenInGame;
			if (bIsShown)
			{
				AddMesh(*Template, ShieldRailGhostPrivate::GetTransformInActor(*Template, *Class), Material);
			}
			return true;
		});
}

void AShieldRailGhost::SetMaterial(UMaterialInterface* Material)
{
	for (UStaticMeshComponent* Mesh : M_Meshes)
	{
		for (int32 Slot = 0; IsValid(Mesh) && IsValid(Material) && Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			Mesh->SetMaterial(Slot, Material);
		}
	}
}

void AShieldRailGhost::AddMesh(
	const UStaticMeshComponent& Template, const FTransform& Transform, UMaterialInterface* Material)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(Template.GetStaticMesh());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetRelativeTransform(Transform);
	for (int32 Slot = 0; IsValid(Material) && Slot < Mesh->GetNumMaterials(); ++Slot)
	{
		Mesh->SetMaterial(Slot, Material);
	}
	Mesh->RegisterComponent();
	M_Meshes.Add(Mesh);
}
