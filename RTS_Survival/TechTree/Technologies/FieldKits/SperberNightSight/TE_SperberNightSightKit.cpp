// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "TE_SperberNightSightKit.h"

#include "BehSperberNightSight.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

const FName UTE_SperberNightSightKit::LampComponentName = TEXT("SperberLamp");

namespace SperberNightSightKitPrivate
{
	const UObject* GetSperberTurretMeshAsset(const UMeshComponent* MeshComponent)
	{
		if (const UStaticMeshComponent* StaticMeshComponent = Cast<UStaticMeshComponent>(MeshComponent))
		{
			return StaticMeshComponent->GetStaticMesh();
		}
		if (const USkinnedMeshComponent* SkinnedMeshComponent = Cast<USkinnedMeshComponent>(MeshComponent))
		{
			return SkinnedMeshComponent->GetSkinnedAsset();
		}
		return nullptr;
	}
}

UTE_SperberNightSightKit::UTE_SperberNightSightKit()
{
	Technology = ETechnology::Tech_FieldKit_SperberNightSight;
	// The owner's pick (2026-12-15): the Panthers and the Panther II. Panzer V III / IV and the JagdPanther are not
	// asked for.
	TanksToApplyTo = {
		ETankSubtype::Tank_PantherD,
		ETankSubtype::Tank_PantherG,
		ETankSubtype::Tank_PantherII,
	};
	// The owner's pick (2026-12-15): +10% vision and +20% accuracy, added by UTechnologyEffect::ApplyOnTank.
	BehaviourClassToApply = UBehSperberNightSight::StaticClass();
}

void UTE_SperberNightSightKit::ApplyOnTank_Internal(ATankMaster* Tank)
{
	if (not IsValid(Tank))
	{
		return;
	}
	if (not IsValid(LampMesh))
	{
		RTSFunctionLibrary::ReportError("Sperber Night Sight: the kit's TEBP has no LampMesh; "
			"run Source/Tools/LampBeams/setup_lamp_beams.py.");
		return;
	}
	bool bMountedAny = false;
	for (ACPPTurretsMaster* Turret : GetTankTurrets(Tank))
	{
		bMountedAny |= MountLampOnTurret(Turret);
	}
	if (not bMountedAny)
	{
		ReportMissingPlacement(Tank);
	}
}

bool UTE_SperberNightSightKit::MountLampOnTurret(ACPPTurretsMaster* Turret) const
{
	if (not IsValid(Turret))
	{
		return false;
	}
	if (const UActorComponent* Existing = Turret->FindComponentByTag<UStaticMeshComponent>(LampComponentName))
	{
		return IsValid(Existing);
	}
	FSperberLampPlacement Placement;
	UMeshComponent* TurretMesh = FindTurretMeshWithPlacement(Turret, Placement);
	if (not IsValid(TurretMesh))
	{
		return false;
	}
	return IsValid(CreateLampComponent(Turret, TurretMesh, Placement));
}

UMeshComponent* UTE_SperberNightSightKit::FindTurretMeshWithPlacement(const ACPPTurretsMaster* Turret,
                                                                       FSperberLampPlacement& OutPlacement) const
{
	TArray<UMeshComponent*> TurretMeshes;
	Turret->GetComponents<UMeshComponent>(TurretMeshes);
	UMeshComponent* HiddenMatch = nullptr;
	for (UMeshComponent* TurretMesh : TurretMeshes)
	{
		const FSperberLampPlacement* Placement = IsValid(TurretMesh)
			                                         ? FindPlacementForAsset(
				                                         SperberNightSightKitPrivate::GetSperberTurretMeshAsset(TurretMesh))
			                                         : nullptr;
		if (Placement == nullptr)
		{
			continue;
		}
		if (TurretMesh->IsVisible())
		{
			OutPlacement = *Placement;
			return TurretMesh;
		}
		if (HiddenMatch == nullptr)
		{
			HiddenMatch = TurretMesh;
			OutPlacement = *Placement;
		}
	}
	return HiddenMatch;
}

const FSperberLampPlacement* UTE_SperberNightSightKit::FindPlacementForAsset(const UObject* MeshAsset) const
{
	if (not IsValid(MeshAsset))
	{
		return nullptr;
	}
	const FSoftObjectPath MeshAssetPath(MeshAsset);
	for (const FSperberLampPlacement& Placement : Placements)
	{
		if (Placement.TurretMesh.ToSoftObjectPath() == MeshAssetPath)
		{
			return &Placement;
		}
	}
	return nullptr;
}

UStaticMeshComponent* UTE_SperberNightSightKit::CreateLampComponent(ACPPTurretsMaster* Turret,
                                                                    UMeshComponent* TurretMesh,
                                                                    const FSperberLampPlacement& Placement) const
{
	// Owned by the turret actor: the fog of war hides the turret actor, and turret toss / death take it away.
	UStaticMeshComponent* Lamp = NewObject<UStaticMeshComponent>(Turret, LampComponentName);
	if (not IsValid(Lamp))
	{
		RTSFunctionLibrary::ReportError("Sperber Night Sight: could not create the lamp on " + Turret->GetName());
		return nullptr;
	}
	Lamp->ComponentTags.Add(LampComponentName);
	Lamp->SetStaticMesh(LampMesh);
	Lamp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lamp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Lamp->SetGenerateOverlapEvents(false);
	Lamp->SetCanEverAffectNavigation(false);
	Lamp->bReceivesDecals = false;
	// The beam is long and see-through: it must not grow the turret's bounds or cast a shadow.
	Lamp->bUseAttachParentBound = false;
	Lamp->SetCastShadow(false);
	Lamp->SetupAttachment(TurretMesh);
	Lamp->SetRelativeLocationAndRotation(Placement.LampTransform.GetLocation(),
	                                     Placement.LampTransform.GetRotation());
	Lamp->RegisterComponent();
	Turret->AddInstanceComponent(Lamp);
	Lamp->SetWorldScale3D(Placement.LampTransform.GetScale3D());
	Lamp->SetVisibility(TurretMesh->IsVisible());
	return Lamp;
}

TArray<ACPPTurretsMaster*> UTE_SperberNightSightKit::GetTankTurrets(const ATankMaster* Tank)
{
	TArray<ACPPTurretsMaster*> Turrets;
	TArray<UChildActorComponent*> ChildActorComponents;
	Tank->GetComponents<UChildActorComponent>(ChildActorComponents);
	for (const UChildActorComponent* ChildActorComponent : ChildActorComponents)
	{
		if (ACPPTurretsMaster* Turret = IsValid(ChildActorComponent)
			                                ? Cast<ACPPTurretsMaster>(ChildActorComponent->GetChildActor())
			                                : nullptr)
		{
			Turrets.Add(Turret);
		}
	}
	return Turrets;
}

void UTE_SperberNightSightKit::ReportMissingPlacement(const ATankMaster* Tank) const
{
	FString MeshNames;
	for (const ACPPTurretsMaster* Turret : GetTankTurrets(Tank))
	{
		TArray<UMeshComponent*> TurretMeshes;
		Turret->GetComponents<UMeshComponent>(TurretMeshes);
		for (const UMeshComponent* TurretMesh : TurretMeshes)
		{
			MeshNames += GetNameSafe(SperberNightSightKitPrivate::GetSperberTurretMeshAsset(TurretMesh)) + TEXT(" ");
		}
	}
	RTSFunctionLibrary::ReportError("Sperber Night Sight: no placement in the kit's TEBP matches a turret mesh of "
		+ Tank->GetName() + " (turret meshes: " + MeshNames + "); this Panther gets no lamp.");
}
