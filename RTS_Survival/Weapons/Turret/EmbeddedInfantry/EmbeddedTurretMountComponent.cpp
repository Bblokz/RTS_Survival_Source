// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "EmbeddedTurretMountComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "EmbeddedGrenadeLauncherTurret.h"
#include "RTS_Survival/Units/Tanks/Net/RTSNetFittings.h"

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/RTSNetSharedPick.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

UEmbeddedTurretMountComponent::UEmbeddedTurretMountComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ACPPTurretsMaster* UEmbeddedTurretMountComponent::GetMountedTurret() const
{
	if (not M_MountChildActorComponent || not GetIsValidMountChildActorComponent())
	{
		return nullptr;
	}
	return Cast<ACPPTurretsMaster>(M_MountChildActorComponent->GetChildActor());
}

void UEmbeddedTurretMountComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_ScheduleMount();
}

void UEmbeddedTurretMountComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_MountTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void UEmbeddedTurretMountComponent::RequestMount()
{
	if (bM_IsMountBlocked || IsValid(GetMountedTurret()))
	{
		return;
	}
	if (not HasBegunPlay())
	{
		bM_IsMountRequested = true;
		return;
	}
	ScheduleMount();
}

void UEmbeddedTurretMountComponent::NetCopy_FinishScheduledMount()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->GetTimerManager().TimerExists(M_MountTimerHandle))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_MountTimerHandle);
	MountTurret();
}

void UEmbeddedTurretMountComponent::Unmount()
{
	bM_IsMountBlocked = true;
	bM_IsMountRequested = false;
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_MountTimerHandle);
	}
	if (not M_MountChildActorComponent || not GetIsValidMountChildActorComponent())
	{
		return;
	}
	auto* const Mounted = GetMountedTurret();
	if (IsValid(Mounted) && FRTSNetRole::GetIsConnectedClient(*this))
	{
		RTSNetFittings::Silence(*Mounted);
	}
	UnregisterTurretFromOwner(Mounted);
	// Destroying the child actor component destroys the turret actor with it.
	M_MountChildActorComponent->DestroyComponent();
	M_MountChildActorComponent = nullptr;
}

void UEmbeddedTurretMountComponent::BeginPlay_ScheduleMount()
{
	const bool bWaitsForTechnology = RequiredTechnology != ETechnology::Tech_NONE;
	if (bWaitsForTechnology && not bM_IsMountRequested)
	{
		return;
	}
	bM_IsMountRequested = false;
	ScheduleMount();
}

void UEmbeddedTurretMountComponent::ScheduleMount()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || bM_IsMountBlocked)
	{
		return;
	}
	if (World->GetTimerManager().IsTimerActive(M_MountTimerHandle))
	{
		return;
	}
	if (EmbeddedTurretClasses.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("UEmbeddedTurretMountComponent on " + GetNameSafe(GetOwner())
			+ " has no EmbeddedTurretClasses; no turret is mounted.");
		return;
	}

	const TWeakObjectPtr<UEmbeddedTurretMountComponent> WeakThis(this);
	M_MountTimerHandle = World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->MountTurret();
	}));
}

void UEmbeddedTurretMountComponent::MountTurret(const int32 ClassIndex)
{
	M_MountTimerHandle.Invalidate();
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner) || Owner->IsActorBeingDestroyed() || bM_IsMountBlocked || IsValid(GetMountedTurret()))
	{
		return;
	}

	UMeshComponent* TargetMesh = FindMountMesh();
	if (not IsValid(TargetMesh))
	{
		ReportMountMeshNotFound();
		return;
	}

	const TSubclassOf<ACPPTurretsMaster> ChosenTurretClass = EmbeddedTurretClasses.IsValidIndex(ClassIndex)
		? EmbeddedTurretClasses[ClassIndex] : GetRandomEmbeddedTurretClass();
	if (not IsValid(ChosenTurretClass))
	{
		RTSFunctionLibrary::ReportError("UEmbeddedTurretMountComponent on " + GetNameSafe(Owner)
			+ " has no valid entry in EmbeddedTurretClasses; no turret is mounted.");
		return;
	}

	M_MountChildActorComponent = CreateMountChildActorComponent(TargetMesh, ChosenTurretClass);
	if (not GetIsValidMountChildActorComponent())
	{
		return;
	}

	ACPPTurretsMaster* Turret = GetMountedTurret();
	if (not IsValid(Turret))
	{
		RTSFunctionLibrary::ReportError("UEmbeddedTurretMountComponent on " + GetNameSafe(Owner)
			+ " failed to spawn its turret " + GetNameSafe(ChosenTurretClass.Get()));
		return;
	}
	RegisterTurretWithOwner(Turret);
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		RTSNetFittings::PrepareCopy(*Turret, *GetOwner());
		return;
	}
	if (AEmbeddedGrenadeLauncherTurret* GrenadeGunner = Cast<AEmbeddedGrenadeLauncherTurret>(Turret))
	{
		// The rifle-grenade gunner gives his host its volley card.
		GrenadeGunner->OnMountedOnHost(*GetOwner());
	}
}

TSubclassOf<ACPPTurretsMaster> UEmbeddedTurretMountComponent::GetRandomEmbeddedTurretClass() const
{
	TArray<TSubclassOf<ACPPTurretsMaster>> ValidTurretClasses;
	for (const TSubclassOf<ACPPTurretsMaster>& TurretClass : EmbeddedTurretClasses)
	{
		if (IsValid(TurretClass))
		{
			ValidTurretClasses.Add(TurretClass);
		}
	}

	if (ValidTurretClasses.IsEmpty())
	{
		return nullptr;
	}
	// Networked match: host and client must mount the same turret, so the choice follows a number both have
	// for the owner. A standalone game has no such number and rolls as before.
	uint32 SharedNumber = 0;
	const AActor* const MountOwner = GetOwner();
	if (MountOwner != nullptr && FRTSNetSharedPick::TryGetSharedNumber(*MountOwner, GetName(), SharedNumber))
	{
		return ValidTurretClasses[SharedNumber % static_cast<uint32>(ValidTurretClasses.Num())];
	}
	return ValidTurretClasses[FMath::RandRange(0, ValidTurretClasses.Num() - 1)];
}

UMeshComponent* UEmbeddedTurretMountComponent::FindMountMesh() const
{
	if (not bIsTankInfantryTurret)
	{
		return FindOwnerMeshWithSocket(UMeshComponent::StaticClass());
	}

	switch (MountMesh)
	{
	case EEmbeddedTurretMountMesh::TankTurretSkeletalMesh:
		return FindTankTurretMeshWithSocket(USkeletalMeshComponent::StaticClass());
	case EEmbeddedTurretMountMesh::TankTurretStaticMesh:
		return FindTankTurretMeshWithSocket(UStaticMeshComponent::StaticClass());
	case EEmbeddedTurretMountMesh::TankHullStaticMesh:
		return FindOwnerMeshWithSocket(UStaticMeshComponent::StaticClass());
	case EEmbeddedTurretMountMesh::TankTurretThenHullMesh:
		return FindTankTurretThenHullMeshWithSocket();
	}
	return nullptr;
}

UMeshComponent* UEmbeddedTurretMountComponent::FindTankTurretThenHullMeshWithSocket() const
{
	if (UMeshComponent* TurretMesh = FindTankTurretMeshWithSocket(UMeshComponent::StaticClass()))
	{
		return TurretMesh;
	}
	return FindOwnerMeshWithSocket(UMeshComponent::StaticClass());
}

UMeshComponent* UEmbeddedTurretMountComponent::FindTankTurretMeshWithSocket(
	const TSubclassOf<UMeshComponent> MeshClass) const
{
	const AActor* Owner = GetOwner();
	TArray<UChildActorComponent*> ChildActorComponents;
	Owner->GetComponents<UChildActorComponent>(ChildActorComponents);
	for (const UChildActorComponent* ChildActorComponent : ChildActorComponents)
	{
		if (not IsValid(ChildActorComponent) || ChildActorComponent == M_MountChildActorComponent)
		{
			continue;
		}
		const ACPPTurretsMaster* HostTurret = Cast<ACPPTurretsMaster>(ChildActorComponent->GetChildActor());
		if (not IsValid(HostTurret) || GetIsTurretWithoutMount(HostTurret))
		{
			continue;
		}

		TArray<UMeshComponent*> TurretMeshes;
		HostTurret->GetComponents<UMeshComponent>(TurretMeshes);
		for (UMeshComponent* TurretMesh : TurretMeshes)
		{
			if (GetMeshHasMountSocket(TurretMesh, MeshClass))
			{
				return TurretMesh;
			}
		}
	}
	return nullptr;
}

UMeshComponent* UEmbeddedTurretMountComponent::FindOwnerMeshWithSocket(const TSubclassOf<UMeshComponent> MeshClass) const
{
	TArray<UMeshComponent*> OwnerMeshes;
	GetOwner()->GetComponents<UMeshComponent>(OwnerMeshes);
	for (UMeshComponent* OwnerMesh : OwnerMeshes)
	{
		if (GetMeshHasMountSocket(OwnerMesh, MeshClass))
		{
			return OwnerMesh;
		}
	}
	return nullptr;
}

bool UEmbeddedTurretMountComponent::GetMeshHasMountSocket(
	const UMeshComponent* Mesh,
	const TSubclassOf<UMeshComponent> MeshClass) const
{
	return IsValid(Mesh) && Mesh->IsA(MeshClass) && Mesh->DoesSocketExist(MountSocketName);
}

UChildActorComponent* UEmbeddedTurretMountComponent::CreateMountChildActorComponent(
	UMeshComponent* TargetMesh,
	const TSubclassOf<ACPPTurretsMaster> TurretClass)
{
	AActor* Owner = GetOwner();
	UChildActorComponent* ChildActorComponent = NewObject<UChildActorComponent>(
		Owner, MakeUniqueObjectName(Owner, UChildActorComponent::StaticClass(), TEXT("EmbeddedTurretMount")));
	if (not IsValid(ChildActorComponent))
	{
		return nullptr;
	}

	ChildActorComponent->SetChildActorClass(TurretClass);
	ChildActorComponent->SetupAttachment(TargetMesh, MountSocketName);
	ChildActorComponent->SetRelativeLocation(MountLocalOffset);
	ChildActorComponent->SetCanEverAffectNavigation(false);
	Owner->AddInstanceComponent(ChildActorComponent);
	// Registering spawns the turret, which begins play at once.
	ChildActorComponent->RegisterComponent();
	return ChildActorComponent;
}

void UEmbeddedTurretMountComponent::RegisterTurretWithOwner(ACPPTurretsMaster* Turret) const
{
	AActor* Owner = GetOwner();
	if (ATankMaster* TankOwner = Cast<ATankMaster>(Owner))
	{
		if (FRTSNetRole::GetIsConnectedClient(*this))
		{
			TankOwner->Turrets.AddUnique(Turret);
			Turret->OnSetupTurret(TankOwner);
			return;
		}
		TankOwner->SetupTurret(Turret);
	}
	else if (ABuildingExpansion* BxpOwner = Cast<ABuildingExpansion>(Owner))
	{
		BxpOwner->SetupTurret(Turret);
	}
	else
	{
		RTSFunctionLibrary::ReportError("UEmbeddedTurretMountComponent: owner " + GetNameSafe(Owner)
			+ " is neither a tank nor a building expansion; its turret cannot be commanded.");
	}
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		Turret->SetAutoEngageTargets(false);
	}
}

bool UEmbeddedTurretMountComponent::GetIsTurretWithoutMount(const ACPPTurretsMaster* Turret) const
{
	for (const TSubclassOf<ACPPTurretsMaster>& TurretClass : TurretClassesWithoutMount)
	{
		if (IsValid(TurretClass) && Turret->IsA(TurretClass))
		{
			return true;
		}
	}
	return false;
}

void UEmbeddedTurretMountComponent::UnregisterTurretFromOwner(ACPPTurretsMaster* Turret) const
{
	if (not IsValid(Turret))
	{
		return;
	}
	AActor* Owner = GetOwner();
	if (ATankMaster* TankOwner = Cast<ATankMaster>(Owner))
	{
		TankOwner->RemoveTurret(Turret);
		return;
	}
	if (ABuildingExpansion* BxpOwner = Cast<ABuildingExpansion>(Owner))
	{
		BxpOwner->RemoveTurret(Turret);
	}
}

void UEmbeddedTurretMountComponent::ReportMountMeshNotFound() const
{
	const FString MeshDescription = not bIsTankInfantryTurret
		? TEXT("any mesh")
		: UEnum::GetValueAsString(MountMesh);
	RTSFunctionLibrary::ReportError("UEmbeddedTurretMountComponent on " + GetNameSafe(GetOwner())
		+ " found no " + MeshDescription + " with socket " + MountSocketName.ToString()
		+ "; no turret is mounted.");
}

bool UEmbeddedTurretMountComponent::GetIsValidMountChildActorComponent() const
{
	if (IsValid(M_MountChildActorComponent))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_MountChildActorComponent",
		"GetIsValidMountChildActorComponent",
		GetOwner()
	);
	return false;
}

int32 UEmbeddedTurretMountComponent::NetClassIndex() const
{
	const auto* const Mounted = GetMountedTurret();
	if (not IsValid(Mounted))
	{
		return INDEX_NONE;
	}
	return EmbeddedTurretClasses.IndexOfByPredicate([Mounted](const auto& Entry)
	{
		return Entry.Get() == Mounted->GetClass();
	});
}

void UEmbeddedTurretMountComponent::NetCopy_SetClassIndex(const int32 Index)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (Index == INDEX_NONE)
	{
		Unmount();
		return;
	}
	if (not EmbeddedTurretClasses.IsValidIndex(Index) || not IsValid(EmbeddedTurretClasses[Index].Get()))
	{
		return;
	}
	if (NetClassIndex() == Index && GetIsValidMountChildActorComponent())
	{
		// A swapped turret can take the previous socket with it. Rebuild the rider and its props
		// only if the new socket actually lives on a different mesh.
		const auto* const Target = FindMountMesh();
		if (not IsValid(Target) || M_MountChildActorComponent->GetAttachParent() == Target)
		{
			return;
		}
	}
	// The host can replace a default rider before the guest's first scheduled mount.
	Unmount();
	bM_IsMountBlocked = false;
	// Without its mesh the layout is tried again later, see RTSNetFittings::RetryLater.
	if (IsValid(FindMountMesh()))
	{
		MountTurret(Index);
	}
}

void UEmbeddedTurretMountComponent::NetCopy_Order(AActor& Owner, const TArray<ACPPTurretsMaster*>& Ordered)
{
	if (not FRTSNetRole::GetIsConnectedClient(Owner))
	{
		return;
	}
	if (auto* const Tank = Cast<ATankMaster>(&Owner))
	{
		Tank->Turrets = Ordered;
		return;
	}
	auto* const Expansion = Cast<ABuildingExpansion>(&Owner);
	if (not Expansion)
	{
		return;
	}
	Expansion->M_TTurrets.Reset();
	for (auto* const Turret : Ordered)
	{
		Expansion->M_TTurrets.Add(Turret);
	}
}
