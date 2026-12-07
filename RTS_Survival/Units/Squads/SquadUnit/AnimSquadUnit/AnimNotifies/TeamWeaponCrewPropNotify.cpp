// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TeamWeaponCrewPropNotify.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"

UTeamWeaponCrewPropComponent::UTeamWeaponCrewPropComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	bReceivesDecals = false;
}

void UTeamWeaponCrewPropComponent::AddUser()
{
	M_UserCount++;
}

void UTeamWeaponCrewPropComponent::RemoveUser()
{
	M_UserCount = FMath::Max(M_UserCount - 1, 0);
	if (M_UserCount > 0)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		DestroyComponent();
		return;
	}
	// A looping clip ends and begins its window in the same update; wait one tick before removing the mesh.
	TWeakObjectPtr<UTeamWeaponCrewPropComponent> WeakThis(this);
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->DestroyIfUnused();
		}
	}));
}

bool UTeamWeaponCrewPropComponent::GetMatches(const UStaticMesh* Mesh, const FName AttachBone) const
{
	return GetStaticMesh() == Mesh && GetAttachSocketName() == AttachBone;
}

void UTeamWeaponCrewPropComponent::DestroyAllOnActor(AActor* Owner)
{
	if (not IsValid(Owner))
	{
		return;
	}
	TInlineComponentArray<UTeamWeaponCrewPropComponent*> Props(Owner);
	for (UTeamWeaponCrewPropComponent* Prop : Props)
	{
		if (IsValid(Prop))
		{
			Prop->DestroyComponent();
		}
	}
}

void UTeamWeaponCrewPropComponent::DestroyIfUnused()
{
	if (M_UserCount > 0)
	{
		return;
	}
	DestroyComponent();
}

void UAnimNotifyState_TeamWeaponCrewProp::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
                                                      float TotalDuration,
                                                      const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (not IsValid(MeshComp) || not IsValid(PropMesh))
	{
		return;
	}
	AActor* Owner = MeshComp->GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	UTeamWeaponCrewPropComponent* Prop = FindProp(*Owner);
	if (not IsValid(Prop))
	{
		Prop = CreateProp(*Owner, *MeshComp);
	}
	if (IsValid(Prop))
	{
		Prop->AddUser();
	}
}

void UAnimNotifyState_TeamWeaponCrewProp::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
                                                    const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (not IsValid(MeshComp) || not IsValid(MeshComp->GetOwner()))
	{
		return;
	}
	UTeamWeaponCrewPropComponent* Prop = FindProp(*MeshComp->GetOwner());
	if (IsValid(Prop))
	{
		Prop->RemoveUser();
	}
}

FString UAnimNotifyState_TeamWeaponCrewProp::GetNotifyName_Implementation() const
{
	return IsValid(PropMesh) ? FString::Printf(TEXT("Crew Prop: %s"), *PropMesh->GetName()) : TEXT("Crew Prop");
}

UTeamWeaponCrewPropComponent* UAnimNotifyState_TeamWeaponCrewProp::FindProp(const AActor& Owner) const
{
	TInlineComponentArray<UTeamWeaponCrewPropComponent*> Props(&Owner);
	for (UTeamWeaponCrewPropComponent* Prop : Props)
	{
		if (IsValid(Prop) && Prop->GetMatches(PropMesh, AttachBone))
		{
			return Prop;
		}
	}
	return nullptr;
}

UTeamWeaponCrewPropComponent* UAnimNotifyState_TeamWeaponCrewProp::CreateProp(
	AActor& Owner, USkeletalMeshComponent& MeshComp) const
{
	UTeamWeaponCrewPropComponent* Prop = NewObject<UTeamWeaponCrewPropComponent>(&Owner);
	if (not IsValid(Prop))
	{
		return nullptr;
	}
	Prop->SetStaticMesh(PropMesh);
	Prop->SetupAttachment(&MeshComp, AttachBone);
	Prop->SetRelativeTransform(RelativeTransform);
	Prop->RegisterComponent();
	return Prop;
}
