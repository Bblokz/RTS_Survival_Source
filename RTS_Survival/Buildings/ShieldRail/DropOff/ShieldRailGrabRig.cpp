// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailGrabRig.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

namespace ShieldRailPartsPrivate
{
	template <typename ComponentType>
	ComponentType* AddMesh(AActor& Owner, UStaticMesh* Mesh, const FVector& Location)
	{
		ComponentType* Part = NewObject<ComponentType>(&Owner);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetGenerateOverlapEvents(false);
		Part->SetReceivesDecals(false);
		Part->SetupAttachment(Owner.GetRootComponent());
		Part->SetRelativeLocation(Location);
		Part->RegisterComponent();
		Owner.AddInstanceComponent(Part);
		return Part;
	}

	void Show(UStaticMeshComponent* Load, const FVector& Location, const bool bIsShown)
	{
		if (IsValid(Load))
		{
			Load->SetRelativeLocation(Location);
			Load->SetVisibility(bIsShown);
		}
	}
}

UStaticMeshComponent* ShieldRailParts::Add(AActor& Owner, UStaticMesh* Mesh, const FVector& Location)
{
	return ShieldRailPartsPrivate::AddMesh<UStaticMeshComponent>(Owner, Mesh, Location);
}

UInstancedStaticMeshComponent* ShieldRailParts::AddCopies(AActor& Owner, UStaticMesh* Mesh)
{
	return ShieldRailPartsPrivate::AddMesh<UInstancedStaticMeshComponent>(Owner, Mesh, FVector::ZeroVector);
}

void FShieldRailGrabRig::Create(AActor& Owner, const FShieldRailGrabDesign& Design)
{
	M_Design = Design;
	M_Rope = ShieldRailParts::Add(Owner, Design.Rope);
	M_Head = ShieldRailParts::Add(Owner, Design.Head);
	M_JawRight = ShieldRailParts::Add(Owner, Design.Jaw);
	M_JawLeft = ShieldRailParts::Add(Owner, Design.Jaw);
	M_RadixiteLoad = ShieldRailParts::Add(Owner, Design.RadixiteLoad);
	M_MetalLoad = ShieldRailParts::Add(Owner, Design.MetalLoad);
	for (const TWeakObjectPtr<UStaticMeshComponent>& Part : {M_Head, M_JawRight, M_JawLeft, M_RadixiteLoad, M_MetalLoad})
	{
		Part->SetRelativeScale3D(FVector(Design.Scale));
	}
}

void FShieldRailGrabRig::Place(
	const FVector& RopeTop, const double HeadHeight, const double JawOpening, const ERTSResourceType Load) const
{
	if (not M_Head.IsValid() || not M_Rope.IsValid() || not M_JawRight.IsValid() || not M_JawLeft.IsValid())
	{
		return;
	}
	const FVector Head(RopeTop.X, RopeTop.Y, HeadHeight);
	const double RopeLength = FMath::Max(1.0, RopeTop.Z - HeadHeight);
	M_Rope->SetRelativeLocation(RopeTop);
	M_Rope->SetRelativeScale3D(FVector(M_Design.Scale, M_Design.Scale, RopeLength / M_Design.RopeMeshLength));
	M_Head->SetRelativeLocation(Head);
	const FVector Hinge(0.0, M_Design.HingeSpread * M_Design.Scale, -M_Design.HingeBelowHead * M_Design.Scale);
	const FQuat Open(FVector::XAxisVector, FMath::DegreesToRadians(M_Design.OpenDegrees * JawOpening));
	M_JawRight->SetRelativeLocationAndRotation(Head + Hinge, Open);
	M_JawLeft->SetRelativeLocationAndRotation(
		Head + Hinge * FVector(1.0, -1.0, 1.0), FQuat(FVector::ZAxisVector, UE_DOUBLE_PI) * Open);
	const FVector LoadPlace = Head - FVector(0.0, 0.0, M_Design.LoadBelowHead * M_Design.Scale);
	ShieldRailPartsPrivate::Show(M_RadixiteLoad.Get(), LoadPlace, Load == ERTSResourceType::Resource_Radixite);
	ShieldRailPartsPrivate::Show(M_MetalLoad.Get(), LoadPlace, Load == ERTSResourceType::Resource_Metal);
}
