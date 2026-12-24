// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#include "EnergyComp.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

#include "Components/MeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourWeapon/LowEnergyBehaviour.h"
#include "RTS_Survival/Buildings/EnergyComponent/Settings/RTSEnergyGameSettings.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"


// Sets default values for this component's properties
UEnergyComp::UEnergyComp(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UEnergyComp::SetEnabled(const bool bEnabled)
{
	bM_IsEnabled = bEnabled;
	SyncHumanGridRegistration();
}

namespace EnergyCompPrivate
{
	// Copies can begin play before their controller has a passive wallet.
	TSet<TWeakObjectPtr<UEnergyComp>> Copies;

	/** @return The player whose power grid this owner uses: an actor without an owning player counts as the human's. */
	int32 GetGridPlayerOfActor(const AActor* Actor)
	{
		const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(Actor);
		return FRTSPlayers::CommandOwner(OwningPlayer);
	}
}

bool UEnergyComp::GetIsOwnedByHumanPlayer() const
{
	const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(GetOwner());
	return (not FRTSPlayers::HasMatchRoles() && OwningPlayer == INDEX_NONE) || FRTSPlayers::IsHumanPlayer(OwningPlayer);
}

void UEnergyComp::SyncHumanGridRegistration()
{
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	// The player resource manager is the human's power grid: an AI player's building neither supplies it nor
	// draws from it.
	if (FRTSPlayers::HasMatchRoles() && bM_IsOnHumanGrid
		&& M_RegisteredGrid != EnergyCompPrivate::GetGridPlayerOfActor(GetOwner()))
	{
		RemoveFromHumanGrid();
	}
	const bool bShouldBeOnHumanGrid = bM_IsEnabled && GetIsOwnedByHumanPlayer();
	if (bShouldBeOnHumanGrid == bM_IsOnHumanGrid)
	{
		return;
	}
	if (not bShouldBeOnHumanGrid)
	{
		RemoveFromHumanGrid();
		return;
	}
	UPlayerResourceManager* PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(
		this, EnergyCompPrivate::GetGridPlayerOfActor(GetOwner()));
	if (PlayerResourceManager == nullptr)
	{
		ReportNoPlayerResourceManager(TEXT("SyncHumanGridRegistration"));
		return;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		M_RegisteredGrid = EnergyCompPrivate::GetGridPlayerOfActor(GetOwner());
	}
	bM_IsOnHumanGrid = true;
	PlayerResourceManager->RegisterEnergyComponent(this);
}

void UEnergyComp::RemoveFromHumanGrid()
{
	if (not bM_IsOnHumanGrid)
	{
		return;
	}
	bM_IsOnHumanGrid = false;
	// No manager means the world is going down with its grid: nothing to take the component off.
	UPlayerResourceManager* PlayerResourceManager = FRTSPlayers::HasMatchRoles()
		? FRTSPlayerStates::GetResourceManagerOfPlayer(this, M_RegisteredGrid) : FRTS_Statics::GetPlayerResourceManager(this);
	if (PlayerResourceManager != nullptr)
	{
		PlayerResourceManager->DeregisterEnergyComponent(this);
	}
}

void UEnergyComp::OnOwnerOwningPlayerChanged(const uint8 OldOwningPlayer, const uint8 NewOwningPlayer)
{
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		NetCopy_ShowPower(false);
		return;
	}
	SyncHumanGridRegistration();
	if (GetIsOwnedByHumanPlayer() || not bM_IsLowEnergy)
	{
		return;
	}
	// Taken from the human while the human's base was short on power: the new owner has no power grid to be short on.
	constexpr bool bSuppressDuplicateStateError = true;
	OnBaseEnergyChange(false, bSuppressDuplicateStateError);
}

void UEnergyComp::ReportNoPlayerResourceManager(const FString& FunctionName) const
{
	// Buildings dropped in the pre-game hangar's ability preview have no player resources to register with.
	if (FRTS_Statics::GetIsInPreGameHangar(this))
	{
		return;
	}
	RTSFunctionLibrary::ReportError("Failed to get PlayerResourceManager in EnergyComp.cpp"
		"\n at function " + FunctionName + " in EnergyComp.cpp."
		"\n for component: " + GetName());
}


void UEnergyComp::UpgradeEnergy(const int32 Amount)
{
	UpdateEnergySupplied(M_Energy + Amount);
}

void UEnergyComp::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_CacheLowEnergySettings();
	BeginPlay_BindToOwnerOwningPlayerChanges();
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		bM_IsEnabled |= bStartEnabled;
		DetermineLowEnergyStrategy();
		if (GetDoesStrategyUseMaterials())
		{
			EnergyCompPrivate::Copies.Add(this);
		}
		return;
	}
	if (bStartEnabled)
	{
		// Register with the player resource manager.
		SetEnabled(true);
	}
	// An owner set between an early SetEnabled and BeginPlay is not broadcast: follow it here.
	SyncHumanGridRegistration();
	BeginPlay_InitializeLowEnergyStrategy();
	BeginPlay_CheckInitialLowEnergyState();
}

void UEnergyComp::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EnergyCompPrivate::Copies.Remove(this);
	RemoveFromHumanGrid();
	Super::EndPlay(EndPlayReason);
}

void UEnergyComp::OnComponentDestroyed(const bool bDestroyingHierarchy)
{
	RemoveFromHumanGrid();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UEnergyComp::BeginDestroy()
{
	bM_IsShuttingDown = true;
	Super::BeginDestroy();
}

void UEnergyComp::InitEnergyComponent(const int32 Energy)
{
	UpdateEnergySupplied(Energy);
}

void UEnergyComp::CacheOwnerMaterials()
{
	CacheMeshesFromActor(GetOwner());
}

void UEnergyComp::UpdateEnergySupplied(const int32 NewEnergySupplied)
{
	const int32 OldEnergy = M_Energy;
	M_Energy = NewEnergySupplied;
	// Only an enabled component of the human is registered.
	if (not bM_IsOnHumanGrid)
	{
		return;
	}
	UPlayerResourceManager* PlayerResourceManager = FRTSPlayers::HasMatchRoles()
		? FRTSPlayerStates::GetResourceManagerOfPlayer(this, M_RegisteredGrid) : FRTS_Statics::GetPlayerResourceManager(this);
	if (PlayerResourceManager == nullptr)
	{
		ReportNoPlayerResourceManager(TEXT("UpdateEnergySupplied"));
		return;
	}
	// Provide the old energy supply too so we know what amount to subtract before we add the new amount.
	PlayerResourceManager->UpdateEnergySupplyForUpgradedComponent(this, OldEnergy);
}

void UEnergyComp::OnBaseEnergyChange(const bool bIsLowPower, const bool bSuppressErrorsOnJustEnabledEnergyComp)
{
	if (GetIsShuttingDown() || FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}

	if (bIsLowPower == bM_IsLowEnergy)
	{
		ReportDuplicateEnergyState(bIsLowPower, bSuppressErrorsOnJustEnabledEnergyComp);
		return;
	}

	bM_IsLowEnergy = bIsLowPower;

	if (GetDoesStrategyUseMaterials() && GetShouldApplyMaterialChanges())
	{
		ApplyMaterialsForCurrentEnergyState();
	}

	if (GetDoesStrategyUseBehaviour())
	{
		if (bIsLowPower)
		{
			ApplyLowEnergyBehaviour();
			return;
		}
		RemoveLowEnergyBehaviour();
	}
}

void UEnergyComp::BeginPlay_CacheLowEnergySettings()
{
	const URTSEnergyGameSettings* Settings = GetDefault<URTSEnergyGameSettings>();
	if (Settings == nullptr)
	{
		return;
	}

	M_LowEnergyMaterial = Settings->GetLowEnergyMaterial();
	M_LowEnergyBehaviourClass = Settings->GetLowEnergyBehaviourClass();
}

void UEnergyComp::BeginPlay_InitializeLowEnergyStrategy()
{
	DetermineLowEnergyStrategy();

	if (GetDoesStrategyUseMaterials())
	{
		CacheOwnerMaterials();
	}

	if (GetDoesStrategyUseBehaviour())
	{
		CacheOwnerBehaviourComponent();
	}
}

void UEnergyComp::BeginPlay_BindToOwnerOwningPlayerChanges()
{
	const AActor* OwnerActor = GetOwner();
	URTSComponent* OwnerRTSComponent = IsValid(OwnerActor) ? OwnerActor->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(OwnerRTSComponent))
	{
		return;
	}
	OwnerRTSComponent->OnOwningPlayerChanged.RemoveAll(this);
	OwnerRTSComponent->OnOwningPlayerChanged.AddUObject(this, &UEnergyComp::OnOwnerOwningPlayerChanged);
}

void UEnergyComp::BeginPlay_CheckInitialLowEnergyState()
{
	// The low power state is the human's: an AI player's building never starts in it.
	if (not GetIsOwnedByHumanPlayer())
	{
		return;
	}
	UPlayerResourceManager* PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(
		this, EnergyCompPrivate::GetGridPlayerOfActor(GetOwner()));
	if (PlayerResourceManager == nullptr)
	{
		return;
	}

	const bool bIsLowPower = PlayerResourceManager->GetPlayerEnergySupply() < PlayerResourceManager->GetPlayerEnergyDemand();
	if (bIsLowPower)
	{
		OnBaseEnergyChange(true, false);
	}
}

void UEnergyComp::DetermineLowEnergyStrategy()
{
	ELowEnergyStrategy DeterminedStrategy = ELowEnergyStrategy::LES_None;

	if (Cast<ANomadicVehicle>(GetOwner()) != nullptr)
	{
		DeterminedStrategy = ELowEnergyStrategy::LES_ApplyBehaviourOnly;
	}
	else if (Cast<ABuildingExpansion>(GetOwner()) != nullptr)
	{
		DeterminedStrategy = ELowEnergyStrategy::LES_ApplyBehaviourAndChangeMaterials;
	}
	else if (Cast<ATankMaster>(GetOwner()) != nullptr)
	{
		DeterminedStrategy = ELowEnergyStrategy::LES_ApplyBehaviourAndChangeMaterials;
	}

	M_LowEnergyStrategy = OverwriteLowEnergyStrategy != ELowEnergyStrategy::LES_Invalid
		? OverwriteLowEnergyStrategy
		: DeterminedStrategy;
}

void UEnergyComp::CacheOwnerBehaviourComponent()
{
	AActor* OwnerActor = GetOwner();
	if (OwnerActor == nullptr)
	{
		return;
	}

	M_OwnerBehaviourComponent = OwnerActor->FindComponentByClass<UBehaviourComp>();
}

void UEnergyComp::ApplyLowEnergyBehaviour()
{
	if (bM_HasAppliedLowEnergyBehaviour)
	{
		return;
	}

	if (not GetIsValidLowEnergyBehaviourClass())
	{
		return;
	}

	if (not GetIsOwnerBehaviourComponentValid())
	{
		return;
	}

	M_OwnerBehaviourComponent->AddBehaviour(M_LowEnergyBehaviourClass);
	bM_HasAppliedLowEnergyBehaviour = true;
}

void UEnergyComp::RemoveLowEnergyBehaviour()
{
	if (not bM_HasAppliedLowEnergyBehaviour)
	{
		return;
	}

	if (not GetIsOwnerBehaviourComponentValid())
	{
		return;
	}

	M_OwnerBehaviourComponent->RemoveBehaviour(M_LowEnergyBehaviourClass);
	bM_HasAppliedLowEnergyBehaviour = false;
}

void UEnergyComp::CacheMeshComponentMaterials(UMeshComponent* MeshComponent)
{
	if (MeshComponent == nullptr)
	{
		return;
	}

	FEnergyMeshMaterialCache MaterialCache;
	MaterialCache.MeshComponent = MeshComponent;

	const int32 MaterialCount = MeshComponent->GetNumMaterials();
	MaterialCache.OriginalMaterials.Reserve(MaterialCount);

	for (int32 Index = 0; Index < MaterialCount; ++Index)
	{
		MaterialCache.OriginalMaterials.Add(MeshComponent->GetMaterial(Index));
	}

	M_CachedMeshMaterials.Add(MoveTemp(MaterialCache));
}

void UEnergyComp::CacheMeshesFromActor(AActor* ActorToCache)
{
	if (ActorToCache == nullptr)
	{
		return;
	}

	TArray<UMeshComponent*> MeshComponents;
	ActorToCache->GetComponents(MeshComponents);

	for (UMeshComponent* MeshComponent : MeshComponents)
	{
		CacheMeshComponentMaterials(MeshComponent);
	}
}

void UEnergyComp::ApplyLowEnergyMaterials()
{
	if (not GetIsValidLowEnergyMaterial())
	{
		return;
	}

	if (M_CachedMeshMaterials.Num() == 0)
	{
		ReportNoCachedMeshes(TEXT("ApplyLowEnergyMaterials"));
		return;
	}

	for (const FEnergyMeshMaterialCache& MeshCache : M_CachedMeshMaterials)
	{
		if (not MeshCache.MeshComponent.IsValid())
		{
			continue;
		}

		UMeshComponent* MeshComponent = MeshCache.MeshComponent.Get();
		const int32 CurrentMaterialCount = MeshComponent->GetNumMaterials();
		const int32 CachedMaterialCount = MeshCache.OriginalMaterials.Num();

		if (CurrentMaterialCount > CachedMaterialCount)
		{
			ReportInvalidMaterialCache(MeshComponent, CachedMaterialCount, CurrentMaterialCount,
			                           TEXT("ApplyLowEnergyMaterials"));
		}

		for (int32 Index = 0; Index < CurrentMaterialCount; ++Index)
		{
			MeshComponent->SetMaterial(Index, M_LowEnergyMaterial);
		}
	}
}

void UEnergyComp::RestoreOriginalMaterials()
{
	if (M_CachedMeshMaterials.Num() == 0)
	{
		ReportNoCachedMeshes(TEXT("RestoreOriginalMaterials"));
		return;
	}

	for (const FEnergyMeshMaterialCache& MeshCache : M_CachedMeshMaterials)
	{
		if (not MeshCache.MeshComponent.IsValid())
		{
			continue;
		}

		UMeshComponent* MeshComponent = MeshCache.MeshComponent.Get();
		const int32 CurrentMaterialCount = MeshComponent->GetNumMaterials();
		const int32 CachedMaterialCount = MeshCache.OriginalMaterials.Num();

		if (CurrentMaterialCount < CachedMaterialCount && not FRTSNetRole::GetIsConnectedClient(GetWorld()))
		{
			ReportInvalidMaterialCache(MeshComponent, CachedMaterialCount, CurrentMaterialCount,
			                           TEXT("RestoreOriginalMaterials"));
		}

		RestoreMeshSlots(*MeshComponent, MeshCache);
	}
}

void UEnergyComp::RestoreMeshSlots(UMeshComponent& Mesh, const FEnergyMeshMaterialCache& Cache) const
{
	const int32 Count = FMath::Min(Mesh.GetNumMaterials(), Cache.OriginalMaterials.Num());
	const bool bCopy = FRTSNetRole::GetIsConnectedClient(GetWorld());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// A copy can already be packing. Leave construction slots replaced by the new look alone.
		if (bCopy && Mesh.GetMaterial(Index) != M_LowEnergyMaterial)
		{
			continue;
		}
		Mesh.SetMaterial(Index, Cache.OriginalMaterials[Index]);
	}
}

void UEnergyComp::ApplyMaterialsForCurrentEnergyState()
{
	if (bM_IsLowEnergy)
	{
		ApplyLowEnergyMaterials();
	}
	else
	{
		RestoreOriginalMaterials();
	}
	if (FRTSNetCues::GetIsProofOn() && not M_CachedMeshMaterials.IsEmpty() && M_LowEnergyMaterial != nullptr)
	{
		FRTSNetCues::Proof(GetOwner(), TEXT("LowPower"), bM_IsLowEnergy ? TEXT("1") : TEXT("0"));
	}
}

bool UEnergyComp::GetIsOwnerBehaviourComponentValid() const
{
	if (M_OwnerBehaviourComponent.IsValid())
	{
		return true;
	}

	if (GetIsShuttingDown())
	{
		return false;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_OwnerBehaviourComponent"),
		TEXT("GetIsOwnerBehaviourComponentValid"),
		this
	);

	return false;
}

bool UEnergyComp::GetIsValidLowEnergyMaterial() const
{
	if (not IsValid(M_LowEnergyMaterial))
	{
		if (GetIsShuttingDown())
		{
			return false;
		}

		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			TEXT("M_LowEnergyMaterial"),
			TEXT("GetIsValidLowEnergyMaterial"),
			this
		);

		return false;
	}

	return true;
}

bool UEnergyComp::GetIsValidLowEnergyBehaviourClass() const
{
	if (M_LowEnergyBehaviourClass != nullptr)
	{
		return true;
	}

	if (GetIsShuttingDown())
	{
		return false;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_LowEnergyBehaviourClass"),
		TEXT("GetIsValidLowEnergyBehaviourClass"),
		this
	);

	return false;
}

bool UEnergyComp::GetShouldApplyMaterialChanges() const
{
	return true;
}

bool UEnergyComp::GetIsShuttingDown() const
{
	if (bM_IsShuttingDown)
	{
		return true;
	}

	const AActor* OwnerActor = GetOwner();
	if (OwnerActor == nullptr)
	{
		return true;
	}

	return OwnerActor->IsActorBeingDestroyed();
}

bool UEnergyComp::GetDoesStrategyUseMaterials() const
{
	return M_LowEnergyStrategy == ELowEnergyStrategy::LES_ChangeMaterialsOnly
		|| M_LowEnergyStrategy == ELowEnergyStrategy::LES_ApplyBehaviourAndChangeMaterials;
}

bool UEnergyComp::GetDoesStrategyUseBehaviour() const
{
	return M_LowEnergyStrategy == ELowEnergyStrategy::LES_ApplyBehaviourOnly
		|| M_LowEnergyStrategy == ELowEnergyStrategy::LES_ApplyBehaviourAndChangeMaterials;
}

void UEnergyComp::ReportInvalidMaterialCache(const UMeshComponent* MeshComponent, const int32 CachedMaterialCount,
                                             const int32 CurrentMaterialCount, const FString& Context) const
{
	if (GetIsShuttingDown())
	{
		return;
	}

	const FString MeshName = MeshComponent != nullptr ? MeshComponent->GetName() : TEXT("InvalidMesh");
	RTSFunctionLibrary::ReportError(
		"Energy component material cache mismatch in " + Context +
		"\n Mesh: " + MeshName +
		"\n Cached Materials: " + FString::FromInt(CachedMaterialCount) +
		"\n Current Materials: " + FString::FromInt(CurrentMaterialCount) +
		"\n Component: " + GetName());
}

void UEnergyComp::ReportNoCachedMeshes(const FString& Context) const
{
	if (GetIsShuttingDown())
	{
		return;
	}

	RTSFunctionLibrary::ReportError(
		"Energy component found no cached meshes in " + Context +
		"\n Component: " + GetName());
}

void UEnergyComp::ReportDuplicateEnergyState(const bool bAttemptedLowEnergy, const bool bSuppress) const
{
	if (GetIsShuttingDown() || bSuppress)
	{
		return;
	}

	const FString DesiredState = bAttemptedLowEnergy ? TEXT("LowEnergy") : TEXT("EnergyRestored");
	RTSFunctionLibrary::ReportError(
		"Energy component received duplicate state change: " + DesiredState +
		"\n Component: " + GetName());
}

void UEnergyComp::NetCopy_ShowGrid(const UWorld* World, const bool bShortage)
{
	if (not FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	for (auto It = EnergyCompPrivate::Copies.CreateIterator(); It; ++It)
	{
		auto* const Copy = It->Get();
		if (not Copy)
		{
			It.RemoveCurrent();
			continue;
		}
		if (Copy->GetWorld() == World)
		{
			Copy->NetCopy_ShowPower(bShortage);
		}
	}
}

void UEnergyComp::NetCopy_ShowPower(const bool bShortage)
{
	if (GetIsShuttingDown() || not GetDoesStrategyUseMaterials())
	{
		return;
	}
	const auto* const Expansion = Cast<ABuildingExpansion>(GetOwner());
	// NetCopy_ShowBuilt replaces the construction mesh without broadcasting OnBxpConstructed.
	const bool bReady = Expansion ? Expansion->GetStatus() == EBuildingExpansionStatus::BXS_Built
		: GetShouldApplyMaterialChanges();
	const bool bLow = bShortage && bReady && bM_IsEnabled
		&& FRTSPlayerStates::IsLocalPlayer(this, FRTSPlayers::GetOwningPlayerOfActor(GetOwner()));
	if (bLow == bM_IsLowEnergy)
	{
		return;
	}
	if (bLow)
	{
		NetCopy_CacheFinishedMaterials();
	}
	bM_IsLowEnergy = bLow;
	ApplyMaterialsForCurrentEnergyState();
	if (not bLow)
	{
		M_CachedMeshMaterials.Reset();
	}
}

void UEnergyComp::NetCopy_CacheFinishedMaterials()
{
	M_CachedMeshMaterials.Reset();
	const auto* const Expansion = Cast<ABuildingExpansion>(GetOwner());
	if (not Expansion)
	{
		CacheOwnerMaterials();
		return;
	}
	CacheMeshesFromActor(GetOwner());
	const auto Turrets = Expansion->GetTurrets();
	for (auto* const Turret : Turrets)
	{
		if (IsValid(Turret))
		{
			CacheMeshesFromActor(Turret);
		}
	}
}
