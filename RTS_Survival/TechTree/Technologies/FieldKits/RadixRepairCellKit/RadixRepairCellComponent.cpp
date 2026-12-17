// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "RadixRepairCellComponent.h"

#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "TimerManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RadixRepairCellConstants
{
	// Repair and placement checks run on this interval, not every frame.
	constexpr float CellTickSeconds = 0.5f;
	// Variants may set their hull mesh after the kit reached them; wait this many ticks before reporting no match.
	constexpr int32 PlacementGraceTicks = 10;
	const FName CellComponentName = TEXT("RadixRepairCellMesh");

	const UObject* GetMeshAsset(const UMeshComponent* MeshComponent)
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

URadixRepairCellComponent::URadixRepairCellComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URadixRepairCellComponent::StartCell(const FRadixRepairCellSettings& Settings)
{
	M_Settings = Settings;
	if (bM_IsStopped)
	{
		return;
	}
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	M_HealthComponent = Owner->FindComponentByClass<UHealthComponent>();
	M_RTSComponent = Owner->FindComponentByClass<URTSComponent>();
	if (not IsValid(M_CellMesh) && not CreateCellMesh())
	{
		return;
	}
	UpdatePlacement();
	StartCellTimer();
}

void URadixRepairCellComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CellTickHandle);
	}
	Super::EndPlay(EndPlayReason);
}

bool URadixRepairCellComponent::GetIsValidHealthComponent() const
{
	if (M_HealthComponent.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_HealthComponent",
	                                                             "GetIsValidHealthComponent", GetOwner());
	return false;
}

bool URadixRepairCellComponent::GetIsValidRTSComponent() const
{
	if (M_RTSComponent.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_RTSComponent", "GetIsValidRTSComponent",
	                                                             GetOwner());
	return false;
}

bool URadixRepairCellComponent::CreateCellMesh()
{
	AActor* Owner = GetOwner();
	if (not IsValid(M_Settings.CellMesh))
	{
		RTSFunctionLibrary::ReportError("Radixite Repair Cell: the kit's TEBP has no CellMesh; "
			+ GetNameSafe(Owner) + " repairs without showing the cell.");
		return true;
	}
	M_CellMesh = NewObject<UStaticMeshComponent>(Owner, RadixRepairCellConstants::CellComponentName);
	if (not IsValid(M_CellMesh))
	{
		return false;
	}
	M_CellMesh->SetStaticMesh(M_Settings.CellMesh);
	M_CellMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_CellMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	M_CellMesh->SetGenerateOverlapEvents(false);
	M_CellMesh->SetCanEverAffectNavigation(false);
	M_CellMesh->bReceivesDecals = false;
	// Own bounds: a scaled hull root bone must not cull the cell (the KV-5 gun bug).
	M_CellMesh->bUseAttachParentBound = false;
	// Hidden until UpdatePlacement finds the hull mesh, so it never shows at the actor origin.
	M_CellMesh->SetVisibility(false);
	M_CellMesh->SetupAttachment(Owner->GetRootComponent());
	M_CellMesh->RegisterComponent();
	Owner->AddInstanceComponent(M_CellMesh);
	return true;
}

void URadixRepairCellComponent::StartCellTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || World->GetTimerManager().IsTimerActive(M_CellTickHandle))
	{
		return;
	}
	TWeakObjectPtr<URadixRepairCellComponent> WeakThis(this);
	FTimerDelegate CellTickDelegate;
	CellTickDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->CellTick();
	});
	World->GetTimerManager().SetTimer(M_CellTickHandle, CellTickDelegate, RadixRepairCellConstants::CellTickSeconds,
	                                  true);
}

void URadixRepairCellComponent::CellTick()
{
	if (not GetIsOwnerAlive())
	{
		StopCell();
		return;
	}
	if (not GetIsPlacementCurrent())
	{
		UpdatePlacement();
	}
	TryRepair(RadixRepairCellConstants::CellTickSeconds);
}

bool URadixRepairCellComponent::GetIsOwnerAlive() const
{
	ATankMaster* Tank = Cast<ATankMaster>(GetOwner());
	if (not IsValid(Tank) || not M_HealthComponent.IsValid())
	{
		return false;
	}
	return Tank->IsUnitAlive() && M_HealthComponent->GetCurrentHealth() > 0.f;
}

void URadixRepairCellComponent::StopCell()
{
	bM_IsStopped = true;
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CellTickHandle);
	}
	// A wreck shows no live cell.
	if (IsValid(M_CellMesh))
	{
		M_CellMesh->SetVisibility(false);
	}
}

bool URadixRepairCellComponent::GetIsPlacementCurrent() const
{
	if (not IsValid(M_CellMesh))
	{
		// No cell mesh to place; repair still runs.
		return true;
	}
	const UMeshComponent* HullMesh = M_HullMeshComponent.Get();
	// A hidden hull is searched again each tick: a variant may hide the base hull and show its own.
	if (not IsValid(HullMesh) || not HullMesh->IsVisible())
	{
		return false;
	}
	return M_CellMesh->IsVisible() && RadixRepairCellConstants::GetMeshAsset(HullMesh) == M_PlacedHullAsset.Get();
}

void URadixRepairCellComponent::UpdatePlacement()
{
	if (not IsValid(M_CellMesh))
	{
		return;
	}
	FRadixRepairCellPlacement Placement;
	UMeshComponent* HullMesh = FindHullMeshWithPlacement(Placement);
	if (not IsValid(HullMesh))
	{
		M_HullMeshComponent.Reset();
		M_PlacedHullAsset.Reset();
		M_CellMesh->SetVisibility(false);
		ReportMissingPlacementOnce();
		return;
	}
	M_UnplacedTickCount = 0;
	const UObject* HullAsset = RadixRepairCellConstants::GetMeshAsset(HullMesh);
	const bool bIsSamePlacement = M_HullMeshComponent.Get() == HullMesh && M_PlacedHullAsset.Get() == HullAsset;
	if (not bIsSamePlacement)
	{
		M_HullMeshComponent = HullMesh;
		M_PlacedHullAsset = HullAsset;
		M_CellMesh->AttachToComponent(HullMesh, FAttachmentTransformRules::KeepRelativeTransform);
		M_CellMesh->SetRelativeTransform(Placement.CellTransform);
	}
	// A hidden hull (a vehicle in a transport) hides the cell too; child visibility does not follow on its own.
	M_CellMesh->SetVisibility(HullMesh->IsVisible());
}

UMeshComponent* URadixRepairCellComponent::FindHullMeshWithPlacement(FRadixRepairCellPlacement& OutPlacement) const
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return nullptr;
	}
	TArray<UMeshComponent*> OwnerMeshes;
	Owner->GetComponents<UMeshComponent>(OwnerMeshes);
	UMeshComponent* HiddenMatch = nullptr;
	FRadixRepairCellPlacement HiddenPlacement;
	for (UMeshComponent* OwnerMesh : OwnerMeshes)
	{
		if (not IsValid(OwnerMesh) || OwnerMesh == M_CellMesh)
		{
			continue;
		}
		const FRadixRepairCellPlacement* Placement = FindPlacementForAsset(
			RadixRepairCellConstants::GetMeshAsset(OwnerMesh));
		if (Placement == nullptr)
		{
			continue;
		}
		if (OwnerMesh->IsVisible())
		{
			OutPlacement = *Placement;
			return OwnerMesh;
		}
		if (HiddenMatch == nullptr)
		{
			HiddenMatch = OwnerMesh;
			HiddenPlacement = *Placement;
		}
	}
	OutPlacement = HiddenPlacement;
	return HiddenMatch;
}

const FRadixRepairCellPlacement* URadixRepairCellComponent::FindPlacementForAsset(const UObject* HullAsset) const
{
	if (not IsValid(HullAsset))
	{
		return nullptr;
	}
	const FSoftObjectPath HullAssetPath(HullAsset);
	for (const FRadixRepairCellPlacement& Placement : M_Settings.Placements)
	{
		if (Placement.HullMesh.ToSoftObjectPath() == HullAssetPath)
		{
			return &Placement;
		}
	}
	return nullptr;
}

void URadixRepairCellComponent::ReportMissingPlacementOnce()
{
	++M_UnplacedTickCount;
	if (bM_HasReportedMissingPlacement || M_UnplacedTickCount < RadixRepairCellConstants::PlacementGraceTicks)
	{
		return;
	}
	bM_HasReportedMissingPlacement = true;
	FString MeshNames;
	TArray<UMeshComponent*> OwnerMeshes;
	GetOwner()->GetComponents<UMeshComponent>(OwnerMeshes);
	for (const UMeshComponent* OwnerMesh : OwnerMeshes)
	{
		MeshNames += GetNameSafe(RadixRepairCellConstants::GetMeshAsset(OwnerMesh)) + TEXT(" ");
	}
	RTSFunctionLibrary::ReportError("Radixite Repair Cell: no placement in the kit's TEBP matches a hull mesh of "
		+ GetNameSafe(GetOwner()) + " (meshes: " + MeshNames + "); the cell is hidden but still repairs.");
}

void URadixRepairCellComponent::TryRepair(const float DeltaSeconds) const
{
	// A client's repair cell repairs nothing: health comes from the host. Its tick still places and hides the cell.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not GetIsValidHealthComponent() || not GetIsValidRTSComponent())
	{
		return;
	}
	UHealthComponent* Health = M_HealthComponent.Get();
	const float MaxHealth = Health->GetMaxHealth();
	const float CurrentHealth = Health->GetCurrentHealth();
	const float RepairCeiling = MaxHealth * M_Settings.RepairCeilingFraction;
	if (CurrentHealth <= 0.f || CurrentHealth >= RepairCeiling)
	{
		return;
	}
	if (M_RTSComponent->GetSecondsSinceLastCombatEvent() < M_Settings.OutOfCombatSeconds)
	{
		return;
	}
	const float RepairStep = MaxHealth * M_Settings.RepairFractionOfMaxHealthPerSecond * DeltaSeconds;
	// Hull only (no Heal()): Heal() on a tank also sends module repair work, which belongs to CrewRepair.
	Health->SetCurrentHealth(FMath::Min(RepairCeiling, CurrentHealth + RepairStep));
}
