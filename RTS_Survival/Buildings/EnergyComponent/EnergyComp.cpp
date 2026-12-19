// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#include "EnergyComp.h"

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
	if (GetIsShuttingDown())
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

		if (CurrentMaterialCount < CachedMaterialCount)
		{
			ReportInvalidMaterialCache(MeshComponent, CachedMaterialCount, CurrentMaterialCount,
			                           TEXT("RestoreOriginalMaterials"));
		}

		const int32 MaterialsToApply = FMath::Min(CurrentMaterialCount, CachedMaterialCount);
		for (int32 Index = 0; Index < MaterialsToApply; ++Index)
		{
			MeshComponent->SetMaterial(Index, MeshCache.OriginalMaterials[Index]);
		}
	}
}

void UEnergyComp::ApplyMaterialsForCurrentEnergyState()
{
	if (bM_IsLowEnergy)
	{
		ApplyLowEnergyMaterials();
		return;
	}

	RestoreOriginalMaterials();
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
