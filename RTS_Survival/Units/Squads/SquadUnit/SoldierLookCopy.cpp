// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SoldierLookCopy.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace SoldierLookCopyPrivate
{
	bool GetIsDrawnPart(const UMeshComponent& Part)
	{
		if (Part.IsA<UInstancedStaticMeshComponent>())
		{
			return false;
		}
		const bool bIsCopyableMesh = Part.IsA<UStaticMeshComponent>() || Part.IsA<USkeletalMeshComponent>();
		return bIsCopyableMesh && Part.IsRegistered() && Part.GetVisibleFlag() && not Part.bHiddenInGame;
	}

	/** @return The ancestor of Part that hangs directly on SourceMesh, or null when Part is not under it. */
	const USceneComponent* FindAncestorOnSourceMesh(const USceneComponent& Part, const USkeletalMeshComponent& SourceMesh)
	{
		const USceneComponent* Cursor = &Part;
		while (IsValid(Cursor) && Cursor->GetAttachParent() != &SourceMesh)
		{
			Cursor = Cursor->GetAttachParent();
		}
		return Cursor;
	}

	UMeshComponent* MakeMeshCopy(AActor& TargetOwner, USkeletalMeshComponent& TargetBody, const UMeshComponent& SourcePart,
	                             const USkeletalMeshComponent& SourceMesh)
	{
		if (const UStaticMeshComponent* StaticPart = Cast<UStaticMeshComponent>(&SourcePart))
		{
			UStaticMeshComponent* StaticCopy = NewObject<UStaticMeshComponent>(&TargetOwner);
			StaticCopy->SetStaticMesh(StaticPart->GetStaticMesh());
			return StaticCopy;
		}
		const USkeletalMeshComponent* SkeletalPart = Cast<USkeletalMeshComponent>(&SourcePart);
		if (not IsValid(SkeletalPart))
		{
			return nullptr;
		}
		USkeletalMeshComponent* SkeletalCopy = NewObject<USkeletalMeshComponent>(&TargetOwner);
		SkeletalCopy->SetSkeletalMeshAsset(SkeletalPart->GetSkeletalMeshAsset());
		if (SkeletalPart->LeaderPoseComponent.Get() == &SourceMesh)
		{
			SkeletalCopy->SetLeaderPoseComponent(&TargetBody);
		}
		return SkeletalCopy;
	}

	void CopyAttachedMesh(AActor& TargetOwner, USkeletalMeshComponent& TargetBody, const UMeshComponent& SourcePart,
	                      const USkeletalMeshComponent& SourceMesh)
	{
		const USceneComponent* AncestorOnMesh = FindAncestorOnSourceMesh(SourcePart, SourceMesh);
		if (not IsValid(AncestorOnMesh))
		{
			return;
		}
		const FName SocketName = AncestorOnMesh->GetAttachSocketName();
		// Relative to the socket the part hangs from, so it follows the copy's own pose of that bone.
		const FTransform SocketTransform = SourceMesh.GetSocketTransform(SocketName);
		const FTransform PartToSocket = SourcePart.GetComponentTransform().GetRelativeTransform(SocketTransform);
		UMeshComponent* Copy = MakeMeshCopy(TargetOwner, TargetBody, SourcePart, SourceMesh);
		if (not IsValid(Copy))
		{
			return;
		}
		Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy->SetCanEverAffectNavigation(false);
		Copy->SetGenerateOverlapEvents(false);
		for (int32 MaterialIndex = 0; MaterialIndex < SourcePart.GetNumMaterials(); ++MaterialIndex)
		{
			Copy->SetMaterial(MaterialIndex, SourcePart.GetMaterial(MaterialIndex));
		}
		Copy->SetupAttachment(&TargetBody, SocketName);
		Copy->SetUsingAbsoluteScale(true);
		Copy->SetRelativeTransform(FTransform(PartToSocket.GetRotation(), PartToSocket.GetLocation()));
		Copy->SetRelativeScale3D(SourcePart.GetComponentScale());
		Copy->RegisterComponent();
	}
}

void FSoldierLookCopy::CopyBody(USkeletalMeshComponent& TargetBody, const USkeletalMeshComponent& SourceMesh)
{
	TargetBody.SetSkeletalMeshAsset(SourceMesh.GetSkeletalMeshAsset());
	TargetBody.SetRelativeScale3D(SourceMesh.GetComponentScale());
	for (int32 MaterialIndex = 0; MaterialIndex < SourceMesh.GetNumMaterials(); ++MaterialIndex)
	{
		TargetBody.SetMaterial(MaterialIndex, SourceMesh.GetMaterial(MaterialIndex));
	}
}

void FSoldierLookCopy::CopyAttachedMeshes(AActor& TargetOwner, USkeletalMeshComponent& TargetBody,
                                          const ASquadUnit& SquadUnit, const bool bIncludeAttachedActors)
{
	const USkeletalMeshComponent* SourceMesh = SquadUnit.GetMesh();
	if (not IsValid(SourceMesh))
	{
		return;
	}
	TArray<AActor*> SourceActors;
	if (bIncludeAttachedActors)
	{
		// The weapon is a child actor on a hand socket: walk the attached actors as well as the soldier's own parts.
		SquadUnit.GetAttachedActors(SourceActors, true, true);
	}
	SourceActors.Add(const_cast<ASquadUnit*>(&SquadUnit));
	for (const AActor* SourceActor : SourceActors)
	{
		TArray<UMeshComponent*> Parts;
		SourceActor->GetComponents<UMeshComponent>(Parts);
		for (const UMeshComponent* Part : Parts)
		{
			if (Part == SourceMesh || not SoldierLookCopyPrivate::GetIsDrawnPart(*Part))
			{
				continue;
			}
			SoldierLookCopyPrivate::CopyAttachedMesh(TargetOwner, TargetBody, *Part, *SourceMesh);
		}
	}
}
