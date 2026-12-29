// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertSpotterPlane.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"
#include "RTS_Survival/Units/Aircraft/AircraftAnimInstance/AircraftAnimInstance.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

namespace VelbertSpotterPlanePrivate
{
	constexpr float FadeSeconds = 1.5f;

	/** One component of a Blueprint and where it hangs. */
	struct FPart
	{
		FName Name;
		// None hangs on the actor itself.
		FName Parent;
		FName Socket;
		const USceneComponent* Template = nullptr;
	};

	/** @return All parts, also those a child Blueprint adds to a component of its parent. */
	TArray<FPart> CollectParts(UBlueprintGeneratedClass& Aircraft)
	{
		TArray<FPart> Parts;
		UBlueprintGeneratedClass::ForEachGeneratedClassInHierarchy(&Aircraft, [&Parts, &Aircraft](const UBlueprintGeneratedClass* const Class)
		{
			const USimpleConstructionScript* const Script = Class->SimpleConstructionScript;
			if (not IsValid(Script))
			{
				return true;
			}
			for (USCS_Node* const Node : Script->GetAllNodes())
			{
				const USceneComponent* const Template = Node
					? Cast<USceneComponent>(Node->GetActualComponentTemplate(&Aircraft)) : nullptr;
				if (Template)
				{
					const USCS_Node* const Parent = Script->FindParentNode(Node);
					Parts.Add({Node->GetVariableName(), Parent ? Parent->GetVariableName() : Node->ParentComponentOrVariableName,
					           Node->AttachToName, Template});
				}
			}
			return true;
		});
		return Parts;
	}

	void MakePictureOnly(UPrimitiveComponent& Part)
	{
		Part.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part.SetCanEverAffectNavigation(false);
		// Not on the picture of the ground that the tactical map takes.
		Part.SetHiddenInSceneCapture(true);
	}

	void CopyMaterials(const UMeshComponent& Template, UMeshComponent& Part)
	{
		for (int32 Slot = 0; Slot < Template.GetNumMaterials(); ++Slot)
		{
			Part.SetMaterial(Slot, Template.GetMaterial(Slot));
		}
	}
}

AVelbertSpotterPlane::AVelbertSpotterPlane()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	RootComponent->SetMobility(EComponentMobility::Movable);
	SetActorEnableCollision(false);
	SetCanBeDamaged(false);
	SetActorHiddenInGame(true);
}

void AVelbertSpotterPlane::CopyLook(UClass& AircraftClass, const float Cms)
{
	using namespace VelbertSpotterPlanePrivate;
	UBlueprintGeneratedClass* const Aircraft = Cast<UBlueprintGeneratedClass>(&AircraftClass);
	const TArray<FPart> Parts = Aircraft ? CollectParts(*Aircraft) : TArray<FPart>();
	UE_CLOG(Parts.IsEmpty(), LogVelbert, Warning, TEXT("RTS_VELBERT plane: %s has no parts to show"), *AircraftClass.GetName());
	TMap<FName, USceneComponent*> Copies;
	for (const FPart& Part : Parts)
	{
		Copies.Add(Part.Name, CopyPart(*Part.Template));
	}
	for (const FPart& Part : Parts)
	{
		USceneComponent* const Copy = Copies.FindChecked(Part.Name);
		USceneComponent* const Parent = Copies.FindRef(Part.Parent);
		// The root of the aircraft is where the actor is; only its size counts.
		const FTransform Place = Part.Parent.IsNone() ? FTransform(FQuat::Identity, FVector::ZeroVector, Part.Template->GetRelativeScale3D())
			: Part.Template->GetRelativeTransform();
		Copy->SetupAttachment(Parent && Parent != Copy ? Parent : RootComponent.Get(), Part.Socket);
		Copy->SetRelativeTransform(Place);
	}
	// Backwards: the parent Blueprint comes last in the list, and what hangs on it needs it.
	for (int32 Index = Parts.Num() - 1; Index >= 0; --Index)
	{
		USceneComponent* const Copy = Copies.FindChecked(Parts[Index].Name);
		if (not Copy->IsRegistered())
		{
			Copy->RegisterComponent();
		}
		if (USkeletalMeshComponent* const Mesh = Cast<USkeletalMeshComponent>(Copy))
		{
			TurnPropeller(*Mesh, Cms);
		}
	}
}

void AVelbertSpotterPlane::SetIsFlying(const bool bIsFlying)
{
	if (bM_IsFlying == bIsFlying)
	{
		return;
	}
	bM_IsFlying = bIsFlying;
	SetActorHiddenInGame(not bIsFlying);
	if (not IsValid(M_Engine))
	{
		return;
	}
	if (bIsFlying)
	{
		M_Engine->Play();
		return;
	}
	M_Engine->FadeOut(VelbertSpotterPlanePrivate::FadeSeconds, 0.f);
}

USceneComponent* AVelbertSpotterPlane::CopyPart(const USceneComponent& Template)
{
	using namespace VelbertSpotterPlanePrivate;
	const bool bIsShown = Template.GetVisibleFlag() && not Template.bHiddenInGame;
	const UStaticMeshComponent* const Static = bIsShown ? Cast<UStaticMeshComponent>(&Template) : nullptr;
	const USkeletalMeshComponent* const Skeletal = bIsShown ? Cast<USkeletalMeshComponent>(&Template) : nullptr;
	USceneComponent* Copy = nullptr;
	if (Static && Static->GetStaticMesh())
	{
		UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Static->GetStaticMesh());
		CopyMaterials(*Static, *Mesh);
		MakePictureOnly(*Mesh);
		Copy = Mesh;
	}
	else if (Skeletal && Skeletal->GetSkeletalMeshAsset())
	{
		USkeletalMeshComponent* const Mesh = NewObject<USkeletalMeshComponent>(this);
		Mesh->SetSkeletalMeshAsset(Skeletal->GetSkeletalMeshAsset());
		Mesh->SetAnimInstanceClass(Skeletal->AnimClass);
		CopyMaterials(*Skeletal, *Mesh);
		MakePictureOnly(*Mesh);
		Copy = Mesh;
	}
	else
	{
		Copy = NewObject<USceneComponent>(this);
	}
	Copy->SetMobility(EComponentMobility::Movable);
	AddInstanceComponent(Copy);
	return Copy;
}

void AVelbertSpotterPlane::TurnPropeller(USkeletalMeshComponent& Mesh, const float Cms)
{
	UAircraftAnimInstance* const Anim = Cast<UAircraftAnimInstance>(Mesh.GetAnimInstance());
	if (not IsValid(Anim))
	{
		return;
	}
	// Full speed all the time. Its Init is for real aircraft and is not needed for the propeller.
	Anim->SetMaxMovementSpeed(Cms);
	Anim->UpdateAnim(FRotator::ZeroRotator, Cms);
	if (not IsValid(M_Engine))
	{
		CopySound(Mesh, Cms);
	}
}

void AVelbertSpotterPlane::CopySound(const USkeletalMeshComponent& Mesh, const float Cms)
{
	const UAircraftAnimInstance* const Anim = Cast<UAircraftAnimInstance>(Mesh.GetAnimInstance());
	const FAircraftSoundController Sounds = Anim ? Anim->GetSoundController() : FAircraftSoundController();
	if (not IsValid(Sounds.FlightEngineSound))
	{
		return;
	}
	M_Engine = NewObject<UAudioComponent>(this);
	M_Engine->bAutoActivate = false;
	M_Engine->bAutoDestroy = false;
	M_Engine->bAllowSpatialization = true;
	M_Engine->SetSound(Sounds.FlightEngineSound);
	M_Engine->AttenuationSettings = Sounds.EngineSoundAttenuation;
	if (IsValid(Sounds.EngineSoundConcurrency))
	{
		M_Engine->ConcurrencySet.Add(Sounds.EngineSoundConcurrency);
	}
	M_Engine->SetupAttachment(RootComponent);
	AddInstanceComponent(M_Engine);
	M_Engine->RegisterComponent();
	M_Engine->SetFloatParameter(TEXT("Speed"), Cms);
}
