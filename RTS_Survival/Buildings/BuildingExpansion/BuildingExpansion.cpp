// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Player/ConstructionPreview/PreviewToGridHelpers/PlacementTileReservation.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionNavFootprint.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/RepairPostComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BXPConstructionRules/BXPConstructionRules.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Collapse/DestroySpawnActorsParameters.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Buildings/EnergyComponent/BuildingExpansionEnergyComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/PitDefense/PitDefenseComponent.h"
#include "RTS_Survival/Collapse/CollapseBySwapParameters.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/Collapse/VerticalCollapse/FRTS_VerticalCollapse.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/ResourceConverter/ResourceConverterComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationData.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpOwnerComp/BuildingExpansionOwnerComp.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachedWeaponAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapComp.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpBonuses/PanzerwerferReloadBonus/PanzerwerferReloadBonusSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpBonuses/SchuerzenRackBonus/SchuerzenRackBonusSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpCraneRig/BxpCraneRigComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpAnimatedCrane/BxpAnimatedCraneComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpVeterancy/BxpVeterancy.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/VeterancyCamo/FRTS_VeterancyCamo.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/Weapons/InfantryWeapon/FieldKit/NightOpticsUnlockSubsystem.h"
ABuildingExpansion::ABuildingExpansion(FObjectInitializer const& ObjectInitializer) :
	Super(ObjectInitializer),
	BuildingMeshComponent(nullptr),
	M_ConstructionMesh(nullptr),
	M_BuildingMesh(nullptr),
	M_ProgressBarWidget(nullptr),
	M_BuildingTime(10),
	M_AmountSmokes(0),
	M_SmokeRadius(100.f),
	M_ConstructionAnimationMaterial(nullptr),
	M_Owner(nullptr),
	M_BuildingExpansionType(EBuildingExpansionType::BXT_Invalid),
	M_StatusBuildingExpansion(EBuildingExpansionStatus::BXS_NotUnlocked),
	M_MaterialIndex(0),
	M_TimeElapsedWhenConstructionCancelled(0), M_TargetActor(nullptr),
	bM_IsStandAlone(false)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
	BuildingMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BuildingMeshComponent"));
	if (BuildingMeshComponent)
	{
		// set as root component
		RootComponent = BuildingMeshComponent;
	}
}
void ABuildingExpansion::GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const
{
	OutLocalOffsets = AimOffsetPoints;
}
void ABuildingExpansion::PropagateNewTargetPreference(const ETargetPreference TargetPreference)
{
	for (auto EachTurret : M_TTurrets)
	{
		if (not EachTurret.IsValid())
		{
			continue;
		}
		EachTurret->SetTargetPreference(TargetPreference);
	}
}
ETargetPreference ABuildingExpansion::GetTargetPreference() const
{
	if (M_TTurrets.IsEmpty())
	{
		return ETargetPreference::None;
	}
	for (auto EachTurret : M_TTurrets)
	{
		if (not EachTurret.IsValid())
		{
			continue;
		}
		return EachTurret->GetTargetPreference();
	}
	return ETargetPreference::None;
}

void ABuildingExpansion::OnBuildingExpansionCreatedByOwner(const TScriptInterface<IBuildingExpansionOwner>& NewOwner,
                                                           const EBuildingExpansionStatus NewStatus)
{
	if (not NewOwner)
	{
		RTSFunctionLibrary::ReportError("Attempted to set null owner for BuildingExpansion: " + GetName()
			+ "\n At function ABuildingExpansion::OnBuildingExpansionCreatedByOwner in BuildingExpansion.cpp");
		return;
	}
	M_Owner = NewOwner;
	// Updates the Main game UI too.
	SetStatusAndPropagateToOwner(NewStatus);
	if (bShowPlayerTeamColor)
	{
		// The owner may be known only now for an expansion spawned before its builder handed it over.
		FRTS_TeamColor::RefreshPlayerTeamColorOnActor(this);
	}
	if (UResourceConverterComponent* ResourceConverter = FindComponentByClass<UResourceConverterComponent>())
	{
		ResourceConverter->OnBuildingExpansionOwnerAssigned();
	}
}

void ABuildingExpansion::PlaceForConstruction(
	const FVector& Location,
	const FRotator& Rotation,
	const FName& AttachedToSocketName)
{
	if (M_StatusBuildingExpansion == EBuildingExpansionStatus::BXS_LookingForPlacement)
	{
		OnNewConstructionLocationPropagateStatus(EBuildingExpansionStatus::BXS_BeingBuild, Rotation,
		                                         AttachedToSocketName);
	}
	else
	{
		// The building expansion was packed up and is now being unpacked at a new location.
		OnNewConstructionLocationPropagateStatus(EBuildingExpansionStatus::BXS_BeingUnpacked, Rotation,
		                                         AttachedToSocketName);
	}

	(void)SetActorLocation(Location);
	(void)SetActorRotation(Rotation);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);

	// Set the construction mesh on the building expansion.
	BuildingMeshComponent->SetStaticMesh(M_ConstructionMesh);
	FBuildingExpansionNavFootprint::EnableOnPlacement(*this);
}

void ABuildingExpansion::StartExpansionConstructionAtLocation(
	const FVector& Location,
	const FRotator& Rotation,
	const FName& AttachedToSocketName)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	PlaceForConstruction(Location, Rotation, AttachedToSocketName);

	if (GetUsesDeployAnimation())
	{
		constexpr float NewConstructionProgress = 0.f;
		StartDeployAnimationConstruction(NewConstructionProgress);
		BP_OnStartBxpConstruction();
		return;
	}
	// Caches the original materials and applies the construction materials to all slots.
	// Starts the progress bar and timer to reapply the original materials.
	StartConstructionAnimation(M_BuildingTime);
	BP_OnStartBxpConstruction();
}
void ABuildingExpansion::StartPaidExpansionConstructionAtLocation(
	const FVector& Location,
	const FRotator& Rotation,
	const FName& AttachedToSocketName,
	UPlayerResourceManager* ResourceManager)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	if (M_StatusBuildingExpansion != EBuildingExpansionStatus::BXS_LookingForPlacement || not IsValid(ResourceManager))
	{
		// Unpacking (already paid) or no one to pay: the regular timed construction.
		StartExpansionConstructionAtLocation(Location, Rotation, AttachedToSocketName);
		return;
	}
	const FBxpData BxpData = FRTSPlayers::HasMatchRoles() ? GetBxpData(M_BuildingExpansionType, this)
		: URTSBlueprintFunctionLibrary::BP_GetPlayerBxpData(M_BuildingExpansionType, this);
	M_PaidConstruction.Start(BxpData.Cost.ResourceCosts, M_BuildingTime, ResourceManager);
	PlaceForConstruction(Location, Rotation, AttachedToSocketName);
	if (GetUsesDeployAnimation())
	{
		// Plays toward built but holds at the paid progress (0 until the first second is paid).
		constexpr float NewConstructionProgress = 0.f;
		StartDeployAnimationConstruction(NewConstructionProgress);
	}
	else
	{
		// The payments drive the progress: the materials are cached here and revealed by each paid second.
		CacheOriginalMaterials();
		M_MaterialIndex = 0;
		ApplyConstructionMaterial();
		CreateSmokeSystems(M_AmountSmokes);
		PaidConstruction_SyncProgress(true);
	}
	BP_OnStartBxpConstruction();

	UWorld* World = GetWorld();
	if (not EnsureWorldIsValid(World, "ABuildingExpansion::StartPaidExpansionConstructionAtLocation"))
	{
		return;
	}
	constexpr float PaymentInterval = 1.f;
	constexpr bool bLoop = true;
	World->GetTimerManager().SetTimer(M_PaidConstructionTimerHandle, this, &ABuildingExpansion::PaidConstruction_Tick,
	                                  PaymentInterval, bLoop);
}

bool ABuildingExpansion::GetIsUnfinishedPaidConstruction() const
{
	// Finishing the construction forgets the payments.
	return M_PaidConstruction.GetIsStarted();
}

bool ABuildingExpansion::GetIsPaidConstructionAhead(const int64 QueueOrder) const
{
	return M_PaidConstruction.GetIsActive() && M_PaidConstruction.GetQueueOrder() < QueueOrder;
}

#if RTS_WITH_MAP_TESTS
float ABuildingExpansion::MapTest_GetPaidConstructionFraction() const
{
	return M_PaidConstruction.GetIsStarted() ? M_PaidConstruction.GetPaidFraction() : -1.f;
}
#endif

void ABuildingExpansion::PaidConstruction_Tick()
{
	if (not M_PaidConstruction.GetIsActive())
	{
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_PaidConstructionTimerHandle);
		}
		return;
	}
	if (M_StatusBuildingExpansion != EBuildingExpansionStatus::BXS_BeingBuild)
	{
		// Packing up: no payments until a cancelled pack-up resumes the construction.
		return;
	}
	if (not PaidConstruction_GetIsTurn())
	{
		// An expansion of the same owner that was placed earlier builds first.
		PaidConstruction_SyncProgress(true);
		return;
	}
	EPlayerError Shortfall = EPlayerError::Error_None;
	if (not M_PaidConstruction.TryPayNextTick(Shortfall))
	{
		PaidConstruction_SyncProgress(true);
		const UPlayerResourceManager* ResourceManager = M_PaidConstruction.GetResourceManager();
		if (IsValid(ResourceManager))
		{
			const int32 MissingAmount = FInsufficientResourceText::GetMissingAmountToFinish(
				*ResourceManager, Shortfall, M_PaidConstruction.GetRemainingCost());
			M_PaidConstructionShortfallText.TryShow(this, Shortfall, GetActorLocation(), MissingAmount);
		}
		return;
	}
	PaidConstruction_SyncProgress(false);
	if (not M_PaidConstruction.GetIsActive())
	{
		PaidConstruction_OnFullyPaid();
	}
}

bool ABuildingExpansion::PaidConstruction_GetIsTurn() const
{
	if (not M_Owner.GetObject() || not IsValid(M_Owner.GetObject()))
	{
		return true;
	}
	const int64 MyQueueOrder = M_PaidConstruction.GetQueueOrder();
	for (const FBuildingExpansionItem& EachItem : M_Owner->GetBuildingExpansions())
	{
		const ABuildingExpansion* Other = EachItem.Expansion;
		if (Other == this || not IsValid(Other))
		{
			continue;
		}
		if (Other->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild
			&& Other->GetIsPaidConstructionAhead(MyQueueOrder))
		{
			return false;
		}
	}
	return true;
}

void ABuildingExpansion::PaidConstruction_SyncProgress(const bool bIsPaused)
{
	const float PaidFraction = M_PaidConstruction.GetPaidFraction();
	if (GetIsValidProgressBarWidget() && M_BuildingTime > 0.f)
	{
		// While running, the bar moves on toward the next paid second like a field defense's bar does.
		M_ProgressBarWidget->SyncProgressBar(M_BuildingTime, PaidFraction * M_BuildingTime, bIsPaused);
	}
	if (GetUsesDeployAnimation())
	{
		M_DeployAnimationComponent->SetProgressCap(PaidFraction);
		return;
	}
	RevealCachedMaterialsUpTo(FMath::FloorToInt32(PaidFraction * M_CachedOriginalMaterials.Num()));
}

void ABuildingExpansion::PaidConstruction_OnFullyPaid()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PaidConstructionTimerHandle);
	}
	if (GetUsesDeployAnimation())
	{
		// The deploy plays its last paid part and calls OnDeployAnimationConstructionFinished.
		return;
	}
	RevealCachedMaterialsUpTo(M_CachedOriginalMaterials.Num());
	ResetCachedMaterials();
	OnFinishedExpansionConstruction();
}

bool ABuildingExpansion::PaidConstruction_TryRefundOnPackUpFinished()
{
	if (not M_PaidConstruction.GetIsStarted())
	{
		// Built (the payments are forgotten then) or never paid while built.
		return false;
	}
	if (UPlayerResourceManager* ResourceManager = M_PaidConstruction.GetResourceManager())
	{
		(void)ResourceManager->RefundCosts(M_PaidConstruction.GetPaidCost());
	}
	M_PaidConstruction.Reset();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PaidConstructionTimerHandle);
	}
	// Not packed: EndPlay frees the owner's slot instead of keeping a packed expansion of this type.
	Destroy();
	return true;
}

void ABuildingExpansion::StartFieldDefenseConstruction(const FVector& Location, const FRotator& Rotation)
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	bM_IsFieldDefense = true;
	// Field defenses have no expansion owner; this only sets the status.
	SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_BeingBuild);

	(void)SetActorLocation(Location);
	(void)SetActorRotation(Rotation);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);

	if (GetFieldDefenseUsesDeployAnimation())
	{
		FBuildingExpansionNavFootprint::EnableOnPlacement(*this);
		StartFieldDefenseDeployAnimation();
		BP_OnStartBxpConstruction();
		return;
	}
	BuildingMeshComponent->SetStaticMesh(M_ConstructionMesh);
	FBuildingExpansionNavFootprint::EnableOnPlacement(*this);
	// The queue item drives the progress: the materials are cached here and revealed by each progress sync.
	CacheOriginalMaterials();
	ApplyConstructionMaterial();
	CreateSmokeSystems(M_AmountSmokes);
	BP_OnStartBxpConstruction();
}

void ABuildingExpansion::ReservePlacementTiles(
	const TArray<FVector2D>& TileCenters,
	const float TileStep,
	const float CenterHeight)
{
	(void)FPlacementTileReservation::Reserve(*this, GetRootComponent(), TileCenters, TileStep, CenterHeight,
	                                         M_PlacementTileBlockers);
}

void ABuildingExpansion::SyncFieldDefenseConstructionProgress(
	const float TotalConstructionTime,
	const float ElapsedConstructionTime,
	const bool bIsPaused)
{
	if (not bM_IsFieldDefense || M_StatusBuildingExpansion != EBuildingExpansionStatus::BXS_BeingBuild)
	{
		return;
	}
	if (TotalConstructionTime <= 0.f)
	{
		RTSFunctionLibrary::ReportError("Field defense construction synced with a total time of zero or less."
			"\n See ABuildingExpansion::SyncFieldDefenseConstructionProgress for: " + GetName());
		return;
	}
	if (GetIsValidProgressBarWidget())
	{
		M_ProgressBarWidget->SyncProgressBar(TotalConstructionTime, ElapsedConstructionTime, bIsPaused);
	}
	const float ConstructionProgress = FMath::Clamp(ElapsedConstructionTime / TotalConstructionTime, 0.f, 1.f);
	if (GetFieldDefenseUsesDeployAnimation())
	{
		SyncFieldDefenseDeployAnimation(ConstructionProgress, TotalConstructionTime, bIsPaused);
		return;
	}
	RevealCachedMaterialsUpTo(FMath::FloorToInt32(ConstructionProgress * M_CachedOriginalMaterials.Num()));
}

void ABuildingExpansion::FinishFieldDefenseConstruction()
{
	if (not bM_IsFieldDefense || M_StatusBuildingExpansion != EBuildingExpansionStatus::BXS_BeingBuild)
	{
		return;
	}
	if (GetFieldDefenseUsesDeployAnimation())
	{
		FinishFieldDefenseDeployAnimation();
		OnFinishedExpansionConstruction();
		return;
	}
	RevealCachedMaterialsUpTo(M_CachedOriginalMaterials.Num());
	ResetCachedMaterials();
	OnFinishedExpansionConstruction();
}

#if RTS_WITH_MAP_TESTS
float ABuildingExpansion::MapTest_GetConstructionBarElapsedTime() const
{
	if (not M_ProgressBarWidget.IsValid())
	{
		return -1.f;
	}
	return M_ProgressBarWidget->GetTimeElapsed();
}
#endif

void ABuildingExpansion::RevealCachedMaterialsUpTo(const int32 MaterialCount)
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	const int32 TargetMaterialCount = FMath::Min(MaterialCount, M_CachedOriginalMaterials.Num());
	if (M_MaterialIndex >= TargetMaterialCount)
	{
		return;
	}
	for (; M_MaterialIndex < TargetMaterialCount; ++M_MaterialIndex)
	{
		BuildingMeshComponent->SetMaterial(M_MaterialIndex, M_CachedOriginalMaterials[M_MaterialIndex]);
	}
	// Same spread of smoke puffs as the timed construction animation gives each revealed slot.
	constexpr int32 FewerSmokesThanDefault = -1;
	constexpr int32 MoreSmokesThanDefault = 2;
	CreateSmokeSystems(M_AmountSmokes + FMath::RandRange(FewerSmokesThanDefault, MoreSmokesThanDefault));
}

void ABuildingExpansion::StartPackUpBuildingExpansion(const float TotalTime)
{
	// The construction mesh (moving pieces at loop row 0) takes over for the pack-up.
	M_VatLoopMeshes.Hide();
	CraneRig_HideAtRest();
	if (GetUsesDeployAnimation())
	{
		StartDeployAnimationPackUp(TotalTime);
		return;
	}
	DestroyBuildingAttachments();
	SetAllTurretsDisabled();
	SetMeshToConstructionMesh();
	if (M_StatusBuildingExpansion != EBuildingExpansionStatus::BXS_Built &&
		GetIsValidProgressBarWidget())
	{
		// Get elapesed time from the progress bar to restart the construction if packing is cancelled.
		M_TimeElapsedWhenConstructionCancelled = M_ProgressBarWidget->GetTimeElapsed();
		// The progressbar is still running from construction, stop it.
		M_ProgressBarWidget->StopProgressBar();
	}
	else
	{
		// The building expansion is already built, so we can cache all materials on the building mesh.
		CacheOriginalMaterials();
	}
	SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_BeingPackedUp);

	const int32 CachedMaterialCount = M_CachedOriginalMaterials.Num();
	if (CachedMaterialCount == 0)
	{
		StartFinishMaterialsTimer(TotalTime);
		OnBxpPackingUp.Broadcast();
		BP_OnStartPackUpBxp();
		return;
	}
	const float Interval = TotalTime / CachedMaterialCount;
	// Procedurally apply construction materials to material slots.
	StartAnimationTimer(Interval, false);
	OnBxpPackingUp.Broadcast();
	BP_OnStartPackUpBxp();
}

void ABuildingExpansion::CancelPackUpBuildingExpansion()
{
	const UWorld* World = GetWorld();
	if (not EnsureWorldIsValid(World, "ABuildingExpansion::CancelPackUpBuildingExpansion"))
	{
		return;
	}
	if (GetUsesDeployAnimation())
	{
		CancelDeployAnimationPackUp();
		return;
	}
	SpawnBuildingAttachments();
	SetMeshToBuildingMesh();
	World->GetTimerManager().ClearTimer(MaterialReapplyTimerHandle);
	if (M_PaidConstruction.GetIsStarted())
	{
		// Packed while it was paying for its construction: show the paid progress again; the payments resume.
		SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_BeingBuild);
		ApplyConstructionMaterial();
		M_MaterialIndex = 0;
		PaidConstruction_SyncProgress(true);
		if (not M_PaidConstruction.GetIsActive())
		{
			PaidConstruction_OnFullyPaid();
		}
		OnBxpCancelPackingUp.Broadcast();
		BP_OnCancelledPackUpBxp();
	}
	else if (M_TimeElapsedWhenConstructionCancelled != 0.f)
	{
		// This bxp was packed while being built, restart the construction.
		SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_BeingBuild);
		// We restart the construction animation, note that the materials are already cached!!
		StartConstructionAnimation(M_TimeElapsedWhenConstructionCancelled, false);
		OnBxpCancelPackingUp.Broadcast();
		BP_OnCancelledPackUpBxp();
	}
	else
	{
		if (GetIsValidBuildingMeshComponent())
		{
			for (int32 i = 0; i < M_CachedOriginalMaterials.Num(); ++i)
			{
				BuildingMeshComponent->SetMaterial(i, M_CachedOriginalMaterials[i]);
			}
		}
		ResetCachedMaterials();
		SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_Built);
		M_VatLoopMeshes.ShowAndRestart(GetWorld());
		CraneRig_ShowAtRest();
		OnBxpCancelPackingUp.Broadcast();
		BP_OnCancelledPackUpBxp();
	}
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetTurretsToAutoEngage();
	}
}

void ABuildingExpansion::FinishPackUpExpansion()
{
	if (PaidConstruction_TryRefundOnPackUpFinished())
	{
		return;
	}
	RemoveExtraResourceStorage();
	RemoveFieldDefenseDiscount();
	RemoveGlobalAbilityCooldownBonus();
	RemovePanzerwerferReloadBonus();
	RemoveSchuerzenRackBonus();
	SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_PackedUp);
	BP_OnFinishedPackupBxp();
	Destroy();
}

TArray<UWeaponState*> ABuildingExpansion::GetAllWeapons() const
{
	TArray<UWeaponState*> ValidWeapons = {};
	for (const TWeakObjectPtr<ACPPTurretsMaster>& EachTurret : M_TTurrets)
	{
		if (not EachTurret.IsValid())
		{
			continue;
		}
		for (UWeaponState* EachWeapon : EachTurret->GetWeapons())
		{
			if (not IsValid(EachWeapon))
			{
				continue;
			}
			ValidWeapons.Add(EachWeapon);
		}
	}

	for (UHullWeaponComponent* EachHullWeapon : HullWeapons)
	{
		if (not GetIsValidHullWeapon(EachHullWeapon))
		{
			continue;
		}

		for (UWeaponState* EachWeapon : EachHullWeapon->GetWeapons())
		{
			if (not IsValid(EachWeapon))
			{
				continue;
			}

			ValidWeapons.Add(EachWeapon);
		}
	}

	return ValidWeapons;
}

TArray<ACPPTurretsMaster*> ABuildingExpansion::GetTurrets() const
{
	TArray<ACPPTurretsMaster*> Turrets;
	Turrets.Reserve(M_TTurrets.Num());

	for (const TWeakObjectPtr<ACPPTurretsMaster>& EachTurret : M_TTurrets)
	{
		if (not EachTurret.IsValid())
		{
			continue;
		}

		Turrets.Add(EachTurret.Get());
	}

	return Turrets;
}

void ABuildingExpansion::AddAdditionalHealth(const float AddedHp, const float AddedDamageReduction) const
{
	if (not GetIsValidHealthComponent())
	{
		return;
	}
	HealthComponent->AddHealth(AddedHp, AddedDamageReduction);
}

void ABuildingExpansion::SetupCollisionHitByEnemy(TArray<UPrimitiveComponent*> Primitives)
{
	// The construction script can run before the health base caches the spawn's RTS component.
	const int32 OwnerOfActor = FRTSPlayers::HasMatchRoles()
		? FRTS_TeamColor::ResolveOwner(this) : FRTSPlayers::GetOwningPlayerOfActor(this);
	const int32 OwningPlayer = FRTSPlayers::HasMatchRoles() ? FRTSPlayers::NormalizePlayer(OwnerOfActor)
		: (FRTSPlayers::IsValidPlayer(OwnerOfActor) ? OwnerOfActor : RTSPlayers::HumanPlayer);
	const ECollisionChannel OwnerObjectChannel = FRTSPlayerCollision::GetOwnerObjectChannel(OwningPlayer);
	for (auto EachPrimitive : Primitives)
	{
		if (not IsValid(EachPrimitive))
		{
			continue;
		}
		EachPrimitive->SetCollisionResponseToAllChannels(ECR_Ignore);
		FRTSPlayerCollision::SetWeaponHitResponses(EachPrimitive, OwningPlayer);
		EachPrimitive->SetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE, ECR_Overlap);
		EachPrimitive->SetCollisionObjectType(OwnerObjectChannel);
	}
}

bool ABuildingExpansion::GetIsValidBehaviourComponent() const
{
	if (not IsValid(BehaviourComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "BehaviourComponent",
		                                             "ABuildingExpansion::GetIsValidBehaviourComponent");
		return false;
	}
	return true;
}

void ABuildingExpansion::VerticalDestruction(const FRTSVerticalCollapseSettings& CollapseSettings,
                                             const FCollapseFX& CollapseFX)
{
	TWeakObjectPtr<ABuildingExpansion> WeakThis(this);
	auto OnFinished = [WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->OnVerticalDestructionComplete();
	};
	FRTS_VerticalCollapse::StartVerticalCollapse(
		this,
		CollapseSettings,
		GetCollapseFXWithDeathVfxLifetime(CollapseFX),
		OnFinished);
}

void ABuildingExpansion::SetupComponentCollisions(TArray<UMeshComponent*> MeshComponents,
                                                  TArray<UGeometryCollectionComponent*> GeometryComponents,
                                                  const bool bStaticMeshesAffectNavMesh) const
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	if (MeshComponents.Contains(BuildingMeshComponent))
	{
		RTSFunctionLibrary::ReportWarning("BuildingMeshComponent is already in the MeshComponents array!"
			"\n At function: ABuildingExpansion::SetupComponentCollisions"
			"\n For building expansion: " + GetName());
	}
	MeshComponents.Remove(BuildingMeshComponent);
	const int32 OwningPlayer = RTSComponent->GetOwningPlayer();
	FRTS_CollisionSetup::SetupBuildingExpansionCollision(BuildingMeshComponent, OwningPlayer,
	                                                     bStaticMeshesAffectNavMesh);
	for (const auto EachGeometryComp : GeometryComponents)
	{
		if (not IsValid(EachGeometryComp))
		{
			continue;
		}
		EachGeometryComp->SetCollisionEnabled(ECollisionEnabled::Type::NoCollision);
		EachGeometryComp->SetSimulatePhysics(false);
	}
}

void ABuildingExpansion::BeginDestroy()
{
	DestroyBuildingAttachments();
	(void)SetActorLocation(GetActorLocation() + (0.f, 0.f, 100));
	const UWorld* World = GetWorld();
	if (not EnsureWorldIsValid(World, "ABuildingExpansion:BeginDestroy"))
	{
		Super::BeginDestroy();
		return;
	}
	World->GetTimerManager().ClearTimer(M_BuildingTimerHandle);
	Super::BeginDestroy();
}

void ABuildingExpansion::BeginPlay()
{
	Super::BeginPlay();
	// After the Blueprint's BeginPlay: InitBuildingExpansion has set the expansion type by then.
	BeginPlay_SetupVeterancy();
	BeginPlay_SetupTeamColor();
}

void ABuildingExpansion::BeginPlay_SetupTeamColor()
{
	if (not bShowPlayerTeamColor)
	{
		return;
	}
	FRTS_TeamColor::RefreshPlayerTeamColorOnActor(this);
	URTSComponent* const OwnerComponent = FindComponentByClass<URTSComponent>();
	if (not IsValid(OwnerComponent))
	{
		return;
	}
	OwnerComponent->OnOwningPlayerChanged.AddWeakLambda(this, [this](uint8, uint8)
	{
		FRTS_TeamColor::RefreshPlayerTeamColorOnActor(this);
	});
}

void ABuildingExpansion::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PostInit_GetCargoComponent();
	PostInit_CreateDeployAnimation();
	if (const UWorld* World = GetWorld(); IsValid(World) && World->IsGameWorld())
	{
		// Nothing of the expansion stands before construction; the construction mesh carries the looping pieces.
		M_VatLoopMeshes.Init(*this);
		CraneRig_Init();
	}

	UBehaviourComp* BehaviourComp = FindComponentByClass<UBehaviourComp>();
	BehaviourComponent = BehaviourComp;
	(void)GetIsValidBehaviourComponent();
	BP_PostInit_SetupRTSSubtype();
	// The guest loads placed actors before its GameState arrives. RestoreStartup drains this queue after
	// seat activation and before Blueprint BeginPlay reads the remaining stats in InitBuildingExpansion.
	if (FRTSStartGate::Matches && FRTSNetRole::GetIsConnectedClient(*this) && GetWorld()->URL.HasOption(TEXT("RTSCoop"))
		&& FRTSStartGate::Defer(*this, &ABuildingExpansion::PostInit_SetupAbilitiesAndConverter))
	{
		return;
	}
	PostInit_SetupAbilitiesAndConverter();
}

void ABuildingExpansion::PostInit_SetupAbilitiesAndConverter()
{
	PostInit_SetupAbilities();
#if RTS_WITH_MAP_TESTS
	// Check the original card before the converter removes or replaces any slots.
	if (FRTSNetRole::GetIsConnectedClient(*this) && GetWorld()->URL.HasOption(TEXT("RTSCoop"))
		&& not GetWorld()->HasBegunPlay())
	{
		MapTest_CheckGuestExpansionAbilities();
	}
#endif
	if (UResourceConverterComponent* ResourceConverter = FindComponentByClass<UResourceConverterComponent>())
	{
		ResourceConverter->OnBuildingExpansionAbilitiesInitialized();
	}
}

void ABuildingExpansion::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// A mirrored HQ link must never trigger the gameplay destruction callback below.
	if (FRTSPlayers::HasMatchRoles() && FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		NetCopy_ClearHQSlot();
	}
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PackUpAttachmentRemovalTimerHandle);
		World->GetTimerManager().ClearTimer(M_PaidConstructionTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		// Destroyed without dying or packing up (those already took the storage and the bonuses back).
		RemoveExtraResourceStorage();
		RemoveFieldDefenseDiscount();
		RemoveGlobalAbilityCooldownBonus();
		RemovePanzerwerferReloadBonus();
		RemoveSchuerzenRackBonus();
		// Packed up, cancelled or removed by script: leave the unit manager too (a no-op after UnitDies did).
		DeregisterFromGameUnitManager();
	}

	if (M_StatusBuildingExpansion == EBuildingExpansionStatus::BXS_PackedUp)
	{
		// packed up expansions already have their status set. They are expected to be destroyed at some point but we
		// do not need to update the bxp owner with that (packed status already set in bxp entry).
		return;
	}
	// only notify for “normal destruction,” not level unload, etc.
	if (EndPlayReason == EEndPlayReason::Destroyed && M_Owner && !bM_IsStandAlone)
	{
		// Never provide packed as true here as that would mean we allow to unpack a destroyed bxp with no costs.
		M_Owner->DestroyBuildingExpansion(this, false);
	}
}

void ABuildingExpansion::OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing)
{
	if (not IsValid(BuildingMeshComponent) || not IsValid(FindComponentByClass<UWallHoleDamageComponent>()))
	{
		Super::OnHealthChanged(PercentageLeft, bIsHealing);
		return;
	}
	// Procedural holes live in the building mesh's slot materials (hole instances) and its bounds; the legacy
	// handler's mesh or material swaps would wipe them, so both are put back while its explosions still play.
	UStaticMesh* const MeshBeforeHandler = BuildingMeshComponent->GetStaticMesh();
	TArray<UMaterialInterface*> MaterialsBeforeHandler;
	for (int32 Slot = 0; Slot < BuildingMeshComponent->GetNumMaterials(); ++Slot)
	{
		MaterialsBeforeHandler.Add(BuildingMeshComponent->GetMaterial(Slot));
	}
	Super::OnHealthChanged(PercentageLeft, bIsHealing);
	if (not IsValid(BuildingMeshComponent))
	{
		return;
	}
	if (IsValid(MeshBeforeHandler) && BuildingMeshComponent->GetStaticMesh() != MeshBeforeHandler)
	{
		BuildingMeshComponent->SetStaticMesh(MeshBeforeHandler);
	}
	for (int32 Slot = 0; Slot < MaterialsBeforeHandler.Num(); ++Slot)
	{
		if (BuildingMeshComponent->GetMaterial(Slot) != MaterialsBeforeHandler[Slot])
		{
			BuildingMeshComponent->SetMaterial(Slot, MaterialsBeforeHandler[Slot]);
		}
	}
}

void ABuildingExpansion::UnitDies(const ERTSDeathType DeathType)
{
	// do not call super as it will instantly destroy the actor.
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (URepairPostComponent* Post = FindComponentByClass<URepairPostComponent>())
	{
		Post->DisbandCrew();
	}
	DisableCargoComponent();
	if (IsValid(M_FieldDefenseTrainer))
	{
		// A dead crane builds nothing more; the pits it planned but did not finish die with it, as at the HQ.
		M_FieldDefenseTrainer->OnOwnerDies();
	}
	RemoveExtraResourceStorage();
	RemoveFieldDefenseDiscount();
	RemoveGlobalAbilityCooldownBonus();
	RemovePanzerwerferReloadBonus();
	RemoveSchuerzenRackBonus();

	FRTSNetDeathLook Look;
	Look.Flags = uint8(DeathType);
	FRTSNetEventNotes::NoteDeath(*this, Look);
	SetUnitDying();
	// Like tanks and squads: a dead expansion no longer counts for its owner (abilities, missions, targets).
	DeregisterFromGameUnitManager();
	PlayExpansionDeath();
}

void ABuildingExpansion::DeregisterFromGameUnitManager() const
{
	const URTSComponent* const OwnRTSComponent = GetRTSComponent();
	// Expansions that never joined the game state (previews, survival base dressing) have nothing to leave.
	if (not IsValid(OwnRTSComponent) || not OwnRTSComponent->GetAddToGameState())
	{
		return;
	}
	OwnRTSComponent->DeregisterFromGameState();
}

bool ABuildingExpansion::GetHasBlueprintDeath() const
{
	return GetClass()->IsFunctionImplementedInScript(GET_FUNCTION_NAME_CHECKED(ABuildingExpansion, BP_OnUnitDies));
}

void ABuildingExpansion::DestroyAndSpawnActors(const FDestroySpawnActorsParameters& SpawnParams, FCollapseFX CollapseFX)
{
	CollapseFX = GetCollapseFXWithDeathVfxLifetime(CollapseFX);
	if (DeathSpawnClassesToSkip.IsEmpty())
	{
		Super::DestroyAndSpawnActors(SpawnParams, CollapseFX);
		return;
	}
	FDestroySpawnActorsParameters FilteredParams = SpawnParams;
	FilteredParams.ActorsToSpawn.RemoveAll([this](const FDestroySpawnActor& Entry)
	{
		return DeathSpawnClassesToSkip.ContainsByPredicate([&Entry](const TSoftClassPtr<AActor>& Skip)
		{
			return not Skip.IsNull() && Skip.ToSoftObjectPath() == Entry.ActorToSpawn.ToSoftObjectPath();
		});
	});
	Super::DestroyAndSpawnActors(FilteredParams, CollapseFX);
}

void ABuildingExpansion::SetTurretsToAutoEngage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		if (FRTSNetRole::BlockAutoEngage(*this))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(GetWorld());
#endif
	}
	if (not GetCanMountedWeaponsEngage())
	{
		// Construction (or unpacking) finishing calls this again once the expansion stands.
		return;
	}
	for (auto EachTurret : M_TTurrets)
	{
		if (EachTurret.IsValid())
		{
			EachTurret->SetAutoEngageTargets(false);
		}
	}
	for (const auto EachHullWeapon : HullWeapons)
	{
		if (GetIsValidHullWeapon(EachHullWeapon))
		{
			EachHullWeapon->SetAutoEngageTargets(true);
		}
	}
}

bool ABuildingExpansion::GetIsValidHullWeapon(const UHullWeaponComponent* HullWeapon) const
{
	if (IsValid(HullWeapon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Hull weapon is not valid"
		"\n At function: ABuildingexpansion::GetIsValidHullWeapon"
		"\n For tank: " + GetName());
	return false;
}

void ABuildingExpansion::SetupTurret(ACPPTurretsMaster* NewTurret)
{
	M_TTurrets.Add(NewTurret);
}

void ABuildingExpansion::RemoveTurret(ACPPTurretsMaster* TurretToRemove)
{
	if (not IsValid(TurretToRemove))
	{
		return;
	}

	M_TTurrets.RemoveSingleSwap(TurretToRemove);
}

void ABuildingExpansion::OnTurretInRange(ACPPTurretsMaster* CallingTurret)
{
}

void ABuildingExpansion::OnTurretOutOfRange(const FVector TargetLocation, ACPPTurretsMaster* CallingTurret)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not IsValid(CallingTurret))
	{
		return;
	}
	CallingTurret->SetAutoEngageTargets(false);
}

void ABuildingExpansion::OnMountedWeaponTargetDestroyed(ACPPTurretsMaster* CallingTurret,
                                                        UHullWeaponComponent* CallingHullWeapon, AActor* DestroyedActor,
                                                        const bool bWasDestroyedByOwnWeapons)
{
	if (bWasDestroyedByOwnWeapons)
	{
		OnOwnWeaponKilledActor_GainExperience(DestroyedActor);
	}
	if (not GetIsValidCommandData())
	{
		return;
	}
	if (CallingTurret)
	{
		OnTurretTargetDestroyed(CallingTurret, DestroyedActor);
		return;
	}
	if (CallingHullWeapon)
	{
		OnHullWeaponKilledActor(CallingHullWeapon, DestroyedActor);
	}
}

void ABuildingExpansion::OnFireWeapon(ACPPTurretsMaster* CallingTurret)
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	RTSComponent->SetUnitInCombat(true);
}

void ABuildingExpansion::OnProjectileHit(const bool bBounced)
{
}

int32 ABuildingExpansion::GetOwningPlayer()
{
	if (IsValid(RTSComponent))
	{
		return RTSComponent->GetOwningPlayer();
	}
	RTSFunctionLibrary::ReportNullErrorComponent(
		this,
		"RTSComponent",
		"ABuildingExpansion::GetOwningPlayer");
	return 0;
}

FRotator ABuildingExpansion::GetOwnerRotation() const
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return GetActorRotation();
	}

	return BuildingMeshComponent->GetComponentRotation();
}

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion_ExecuteAttackCommand.inl"
void ABuildingExpansion::TerminateAttackCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetTurretsToAutoEngage();
}

void ABuildingExpansion::TerminateAttackGroundCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetTurretsToAutoEngage();
}

void ABuildingExpansion::ExecuteAttachedWeaponAbilityCommand(
	const FVector TargetLocation, const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UAttachedWeaponAbilityComponent* AbilityComponent = FAbilityHelpers::GetAttachedWeaponAbilityComponent(
		AttachedWeaponAbilityType, this);
	if (not IsValid(AbilityComponent))
	{
		DoneExecutingCommand(EAbilityID::IdAttachedWeapon);
		return;
	}

	AbilityComponent->ExecuteAttachedWeaponAbility(TargetLocation);
	DoneExecutingCommand(EAbilityID::IdAttachedWeapon);
}

void ABuildingExpansion::TerminateAttachedWeaponAbilityCommand(
	const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
}

void ABuildingExpansion::ExecuteTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType)
{
	BP_ExecuteTurretSwapCommand(TurretSwapAbilityType);

	UTurretSwapComp* TurretSwapComp = FAbilityHelpers::GetTurretSwapAbilityComponent(TurretSwapAbilityType, this);
	if (not IsValid(TurretSwapComp))
	{
		DoneExecutingCommand(EAbilityID::IdSwapTurret);
		return;
	}

	TurretSwapComp->ExecuteTurretSwap();
}

void ABuildingExpansion::TerminateTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType)
{
	BP_TerminateTurretSwapCommand(TurretSwapAbilityType);

	UTurretSwapComp* TurretSwapComp = FAbilityHelpers::GetTurretSwapAbilityComponent(TurretSwapAbilityType, this);
	if (not IsValid(TurretSwapComp))
	{
		return;
	}

	TurretSwapComp->TerminateTurretSwap();
}

void ABuildingExpansion::NoQueue_ExecuteSetResourceConversionEnabled(const bool bEnabled)
{
	if (M_StatusBuildingExpansion != EBuildingExpansionStatus::BXS_Built)
	{
		return;
	}

	UResourceConverterComponent* ResourceConverter = FindComponentByClass<UResourceConverterComponent>();
	if (not IsValid(ResourceConverter))
	{
		return;
	}

	ResourceConverter->SetResourceConversionEnabled(bEnabled);
}
void ABuildingExpansion::OnVerticalDestructionComplete()
{
	BP_OnVerticalDestructionComplete();
}
FBxpData ABuildingExpansion::GetBxpData(const EBuildingExpansionType BxpSubType, ABuildingExpansion* BxpRequesting) const
{
	FBxpData BxpData;
	if (not GetIsValidRTSComponent())
	{
		return BxpData;
	}
	if (ACPPGameState* RTSGameState = FRTS_Statics::GetGameState(this))
	{
		if (FRTSPlayers::HasMatchRoles())
		{
			return RTSGameState->GetBxpDataOfPlayer(RTSComponent->GetOwningPlayer(), BxpSubType, BxpRequesting);
		}
		const bool bOwnedByPlayer = FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer());
		BxpData = bOwnedByPlayer
			          ? RTSGameState->GetPlayerBxpData(BxpSubType, BxpRequesting)
			          : RTSGameState->GetEnemyBxpData(BxpSubType, BxpRequesting);
	}
	return BxpData;
}
bool ABuildingExpansion::GetHasValidEnergyComponent() const
{
	if (IsValid(M_BuildingExpansionEnergyComponent))
	{
		return true;
	}
	return false;
}

void ABuildingExpansion::OnInit_FindEnergyComponent(const int32 MyEnergy)
{
	UBuildingExpansionEnergyComponent* EnergyComp = FindComponentByClass<UBuildingExpansionEnergyComponent>();
	if (not IsValid(EnergyComp))
	{
		RTSFunctionLibrary::ReportError("The building expansion: " + GetName() +
			"\n Could not find a building expansion energy component eventhough its energy amount per bxp data is not zero!"
			"\n Energy amount: " + FString::FromInt(MyEnergy));
		return;
	}
	M_BuildingExpansionEnergyComponent = EnergyComp;
	M_BuildingExpansionEnergyComponent->InitEnergyComponent(MyEnergy);
	M_BuildingExpansionEnergyComponent->SetEnabled(true);
}

void ABuildingExpansion::PostInit_GetCargoComponent()
{
	CargoComponent = FindComponentByClass<UCargo>();
}

bool ABuildingExpansion::GetHasValidCargoComponent() const
{
	if (not IsValid(CargoComponent))
	{
		return false;
	}
	return true;
}

void ABuildingExpansion::DisableCargoComponent() const
{
	if (GetHasValidCargoComponent())
	{
		CargoComponent->SetIsEnabled(false);
	}
}

void ABuildingExpansion::DisableAllWeapons()
{
	for (auto eachTurret : M_TTurrets)
	{
		if (eachTurret.IsValid())
		{
			eachTurret->DisableTurret();
		}
	}
	for (auto EachHullWeapon : HullWeapons)
	{
		if (GetIsValidHullWeapon(EachHullWeapon))
		{
			EachHullWeapon->DisableHullWeapon();
		}
	}
}

void ABuildingExpansion::CollapseMesh(UGeometryCollectionComponent* GeoCollapseComp,
                                      TSoftObjectPtr<UGeometryCollection> GeoCollection, UMeshComponent* MeshToCollapse,
                                      FCollapseDuration CollapseDuration, FCollapseForce CollapseForce,
                                      FCollapseFX CollapseFX)
{
	FRTS_Collapse::CollapseMesh(this, GeoCollapseComp, GeoCollection, MeshToCollapse, CollapseDuration, CollapseForce,
	                            GetCollapseFXWithDeathVfxLifetime(CollapseFX));
}

FCollapseFX ABuildingExpansion::GetCollapseFXWithDeathVfxLifetime(const FCollapseFX& CollapseFX) const
{
	FCollapseFX LimitedFX = CollapseFX;
	if (DeathVfxLifetime > 0.f)
	{
		LimitedFX.VfxLifetime = DeathVfxLifetime;
	}
	return LimitedFX;
}

void ABuildingExpansion::CollapseMeshWithSwapping(
	const FSwapToDestroyedMesh CollapseParameters,
	const bool bNoLongerBlockWeaponsPostCollapse,
	UNiagaraSystem* AttachSystem,
	USoundCue* AttachSound,
	const FVector AttachOffset)
{
	if (not IsValid(CollapseParameters.ComponentToSwapOn))
	{
		RTSFunctionLibrary::ReportError(
			"Cannot collapse mesh with swapping for building expansion: ComponentToSwapOn is not valid.");
		return;
	}

	if (bNoLongerBlockWeaponsPostCollapse)
	{
		CollapseParameters.ComponentToSwapOn->SetCollisionResponseToChannel(COLLISION_TRACE_ENEMY, ECR_Ignore);
		CollapseParameters.ComponentToSwapOn->SetCollisionResponseToChannel(COLLISION_TRACE_PLAYER, ECR_Ignore);
	}

	FRTS_Collapse::CollapseSwapMesh(this, CollapseParameters);
	AttemptAttachSpawnSystem(CollapseParameters, AttachSystem);

	if (IsValid(AttachSound))
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			AttachSound,
			AttachOffset,
			FRotator::ZeroRotator,
			1,
			1,
			0,
			CollapseParameters.Attenuation,
			CollapseParameters.SoundConcurrency,
			nullptr,
			nullptr);
	}
}

void ABuildingExpansion::InitBuildingExpansion(
	UStaticMesh* NewConstructionMesh,
	UStaticMesh* NewBuildingMesh,
	UTimeProgressBarWidget* NewProgressBar,
	TArray<UNiagaraSystem*> SmokeSystems,
	const int NewAmountSmokes,
	const float NewSmokeRadius,
	UMaterialInstance* NewConstructionAnimationMaterial,
	EBuildingExpansionType NewBuildingExpansionType,
	TArray<FBuildingAttachment> NewBuildingAttachments, const bool bIsStandAlone,
	const bool bLetBuildingMeshAffectNavMesh)
{
	const FBxpData MyData = GetBxpData(NewBuildingExpansionType, this);
	if (GetIsValidRTSComponent())
	{
		RTSComponent->SetUnitSubtype(ENomadicSubtype::Nomadic_None,
		                             ETankSubtype::Tank_None,
		                             ESquadSubtype::Squad_None,
		                             NewBuildingExpansionType,
		                             EAircraftSubtype::Aircarft_None);
	}
	if (GetIsValidFowComponent())
	{
		FowComponent->SetVisionRadius(MyData.VisionRadius);
	}
	if (MyData.EnergySupply != 0)
	{
		OnInit_FindEnergyComponent(MyData.EnergySupply);
	}
	SetUnitAbilitiesRunTime(MyData.Abilities);
	M_ExtraResourceStorage = MyData.ExtraResourceStorage;
	M_FieldDefenseCostMlt = MyData.FieldDefenseCostMlt;
	M_GlobalAbilityCooldownMlt = MyData.GlobalAbilityCooldownMlt;
	M_PanzerwerferReloadMlt = MyData.PanzerwerferReloadMlt;
	bM_TrainedTanksGetSchuerzen = MyData.bTrainedTanksGetSchuerzen;
	OnInitBuildingExpansion_SetupCollision(bLetBuildingMeshAffectNavMesh);
	if (GetIsValidHealthComponent())
	{
		HealthComponent->InitHealthAndResistance(MyData.ResistancesAndDamageMlt, MyData.Health);
	}
	if (IsValid(NewConstructionMesh))

	{
		M_ConstructionMesh = NewConstructionMesh;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "NewConstructionMesh",
		                                             "ABuildingExpansion::InitBuildingExpansion");
	}
	if (IsValid(NewBuildingMesh))
	{
		M_BuildingMesh = NewBuildingMesh;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "NewBuildingMesh",
		                                             "ABuildingExpansion::InitBuildingExpansion");
	}
	if (UStaticMesh* CraneBuiltMesh = GetCraneBuiltBuildingMesh())
	{
		// The Blueprint's mesh is the whole crane (the construction mesh); built, its moving parts are the crane's own.
		M_BuildingMesh = CraneBuiltMesh;
	}
	OnInit_CacheAuthoredBuildingMaterials();
	if (IsValid(NewProgressBar))
	{
		M_ProgressBarWidget = NewProgressBar;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "NewProgressBar",
		                                             "ABuildingExpansion::InitBuildingExpansion");
	}
	if (MyData.ConstructionTime > 0.f)
	{
		M_BuildingTime = MyData.ConstructionTime;
	}
	else
	{
		M_BuildingTime = 10.f;
	}
	M_SmokeSystems = SmokeSystems;
	M_AmountSmokes = NewAmountSmokes;
	if (NewSmokeRadius > 0.f)
	{
		M_SmokeRadius = NewSmokeRadius;
	}
	else
	{
		M_SmokeRadius = 100.f;
	}
	if (IsValid(NewConstructionAnimationMaterial))
	{
		M_ConstructionAnimationMaterial = NewConstructionAnimationMaterial;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "NewConstructionAnimationMaterial",
		                                             "ABuildingExpansion::InitBuildingExpansion");
	}

	M_BuildingExpansionType = NewBuildingExpansionType;
	M_BuildingAttachments = NewBuildingAttachments;
	bM_IsStandAlone = bIsStandAlone;
	if (bM_IsStandAlone && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		OnBxpStandAlone();
	}
	CheckForUpgrades();
}

void ABuildingExpansion::CheckForUpgrades()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}

	GetRTSComponent()->OnBuildingExpansionInitializedLookingForUpgrades(this);
}

void ABuildingExpansion::OnFinishedExpansionConstruction()
{
	// Paid off: a later pack-up keeps it as a packed expansion like any other built one.
	M_PaidConstruction.Reset();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PaidConstructionTimerHandle);
	}
	if (not GetIsValidProgressBarWidget())
	{
		return;
	}
	SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_Built);

	M_ProgressBarWidget->StopProgressBar();
	// No need to reconstruct when cancelling packing; this bxp is completely built.
	M_TimeElapsedWhenConstructionCancelled = 0.f;
	SpawnBuildingAttachments();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetTurretsToAutoEngage();
	}
	SetMeshToBuildingMesh();
	ApplyExtraResourceStorage();
	ApplyFieldDefenseDiscount();
	ApplyGlobalAbilityCooldownBonus();
	ApplyPanzerwerferReloadBonus();
	ApplySchuerzenRackBonus();
	AddBehavioursWhenBuilt();
	// A built Soviet Research Center gives its owner's soldiers the night optics.
	UNightOpticsUnlockSubsystem::NotifyExpansionBuilt(this);
	// Expansions whose Blueprint sets the type after BeginPlay, and unlisted ones whose turrets stand only now.
	TryEnsureVeterancy();
	// A veteran expansion that packed up and deployed again: the construction put its cached materials back.
	FRTS_VeterancyCamo::ReapplyForCurrentLevel(this);
	M_VatLoopMeshes.ShowAndRestart(GetWorld());
	CraneRig_ShowAtRest();
	InitFieldDefenseTrainer();
	OnBxpConstructed.Broadcast();
	BP_OnFinishedExpansionConstruction();
}

void ABuildingExpansion::CraneRig_Init()
{
	M_AnimatedCrane = FindComponentByClass<UBxpAnimatedCraneComponent>();
	if (IsValid(M_AnimatedCrane))
	{
		M_AnimatedCrane->InitCrane();
	}
	M_CraneRig = FindComponentByClass<UBxpCraneRigComponent>();
	if (not IsValid(M_CraneRig))
	{
		// Most expansions have no crane.
		return;
	}
	M_CraneRig->InitRig();
}

UStaticMesh* ABuildingExpansion::GetCraneBuiltBuildingMesh() const
{
	if (IsValid(M_CraneRig) && IsValid(M_CraneRig->GetBuiltBuildingMesh()))
	{
		return M_CraneRig->GetBuiltBuildingMesh();
	}
	if (IsValid(M_AnimatedCrane))
	{
		return M_AnimatedCrane->GetBuiltBuildingMesh();
	}
	return nullptr;
}

void ABuildingExpansion::CraneRig_ShowAtRest() const
{
	if (IsValid(M_AnimatedCrane))
	{
		M_AnimatedCrane->ShowAtRest();
	}
	if (IsValid(M_CraneRig))
	{
		M_CraneRig->ShowAtRest();
	}
}

void ABuildingExpansion::CraneRig_HideAtRest() const
{
	if (IsValid(M_AnimatedCrane))
	{
		M_AnimatedCrane->HideAtRest();
	}
	if (IsValid(M_CraneRig))
	{
		M_CraneRig->HideAtRest();
	}
}

void ABuildingExpansion::CraneRig_Freeze() const
{
	if (IsValid(M_AnimatedCrane))
	{
		M_AnimatedCrane->Freeze();
	}
	if (IsValid(M_CraneRig))
	{
		M_CraneRig->Freeze();
	}
}

void ABuildingExpansion::InitFieldDefenseTrainer()
{
	const bool bTrainsUnits = ShieldRailMenus::FindProductionLayout(M_BuildingExpansionType) != nullptr;
	const bool bHasQueue = bTrainsUnits || Global_GetIsFieldDefenseBuilderBxpType(M_BuildingExpansionType);
	if (IsValid(M_FieldDefenseTrainer) || not bHasQueue
		|| not IsValid(RTSComponent) || not FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer()))
	{
		return;
	}
	M_FieldDefenseTrainer = NewObject<UTrainerComponent>(this, TEXT("FieldDefenseTrainer"));
	// Registered after BeginPlay, so the component begins play here and finds the selection component and player.
	M_FieldDefenseTrainer->RegisterComponent();
	FTrainerSettings TrainerSettings;
	TrainerSettings.TrainingMesh = BuildingMeshComponent;
	TrainerSettings.StartEnabled = true;
	// The options come from the HQ's field defense tabs (UTrainerComponent::Init_TrySetupSubSectionsFromTrainingLayout).
	const TArray<FTrainingOption> NoFallbackOptions;
	// Nothing walks out of the crane, so it has no rally point.
	TSubclassOf<ARTSRallyPointActor> RallyPointClass = nullptr;
	if (bTrainsUnits)
	{
		TrainerSettings.ExitComponent = ShieldRailPlayerStart::FindOrAddExit(*this);
		RallyPointClass = LoadClass<ARTSRallyPointActor>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/"
			"BaseAndNomadic/RallyPoint/BP_RallyPoint.BP_RallyPoint_C"));
	}
	constexpr bool bUseTrainingPreview = false;
	M_FieldDefenseTrainer->InitUTrainerComponent(NoFallbackOptions, TScriptInterface<ITrainer>(this), TrainerSettings,
	                                             M_ProgressBarWidget.Get(), RallyPointClass, bUseTrainingPreview);
}

void ABuildingExpansion::ApplyExtraResourceStorage()
{
	// Already applied: an unpacked or rebuilt expansion must not stack its storage.
	if (M_ExtraResourceStorage.IsEmpty() || M_ExtraStorageDropOff.IsValid())
	{
		return;
	}
	UResourceDropOff* DropOff = GetOwnerResourceDropOff();
	if (not IsValid(DropOff))
	{
		RTSFunctionLibrary::ReportError("Expansion adds resource storage but its owner has no resource drop off."
			"\n Expansion: " + GetName() +
			"\n At function ABuildingExpansion::ApplyExtraResourceStorage");
		return;
	}
	for (const TPair<ERTSResourceType, int32>& EachStorage : M_ExtraResourceStorage)
	{
		DropOff->AddExpansionStorage(EachStorage.Key, EachStorage.Value);
	}
	M_ExtraStorageDropOff = DropOff;
}

void ABuildingExpansion::RemoveExtraResourceStorage()
{
	if (not M_ExtraStorageDropOff.IsValid())
	{
		// Not applied, or the drop off went first (its owner was destroyed): nothing to take back.
		M_ExtraStorageDropOff.Reset();
		return;
	}
	UResourceDropOff* DropOff = M_ExtraStorageDropOff.Get();
	M_ExtraStorageDropOff.Reset();
	for (const TPair<ERTSResourceType, int32>& EachStorage : M_ExtraResourceStorage)
	{
		DropOff->RemoveExpansionStorage(EachStorage.Key, EachStorage.Value);
	}
}

void ABuildingExpansion::ApplyFieldDefenseDiscount()
{
	// Already registered (an unpacked or rebuilt expansion), or this expansion grants no discount.
	if (bM_IsFieldDefenseDiscountRegistered || M_FieldDefenseCostMlt >= 1.f)
	{
		return;
	}
	// Only the player's prices change: an enemy's office makes nothing cheaper.
	if (not GetIsValidRTSComponent() || not FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer()))
	{
		return;
	}
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not IsValid(GameState))
	{
		RTSFunctionLibrary::ReportError("Expansion grants a field defense discount but there is no game state."
			"\n Expansion: " + GetName() +
			"\n At function ABuildingExpansion::ApplyFieldDefenseDiscount");
		return;
	}
	GameState->RegisterPlayerFieldDefenseCostMlt(this, M_FieldDefenseCostMlt);
	bM_IsFieldDefenseDiscountRegistered = true;
}

void ABuildingExpansion::RemoveFieldDefenseDiscount()
{
	if (not bM_IsFieldDefenseDiscountRegistered)
	{
		return;
	}
	bM_IsFieldDefenseDiscountRegistered = false;
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not IsValid(GameState))
	{
		// The match is ending: the game state and its discount list go with it.
		return;
	}
	GameState->UnregisterPlayerFieldDefenseCostMlt(this);
}

#include "BuildingExpansion_CooldownBonus.inl"

void ABuildingExpansion::ApplyPanzerwerferReloadBonus()
{
	// Already registered (an unpacked or rebuilt expansion), or this expansion grants no bonus.
	if (bM_IsPanzerwerferReloadBonusRegistered || M_PanzerwerferReloadMlt >= 1.f)
	{
		return;
	}
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	UWorld* World = GetWorld();
	UPanzerwerferReloadBonusSubsystem* BonusSubsystem = IsValid(World)
		                                                    ? World->GetSubsystem<UPanzerwerferReloadBonusSubsystem>()
		                                                    : nullptr;
	if (not IsValid(BonusSubsystem))
	{
		RTSFunctionLibrary::ReportError("Expansion grants a Panzerwerfer reload bonus but there is no bonus subsystem."
			"\n Expansion: " + GetName() +
			"\n At function ABuildingExpansion::ApplyPanzerwerferReloadBonus");
		return;
	}
	// Any owner: an enemy's shop speeds up the enemy's own Panzerwerfers.
	BonusSubsystem->RegisterBonusSource(this, RTSComponent->GetOwningPlayer());
	bM_IsPanzerwerferReloadBonusRegistered = true;
}

void ABuildingExpansion::RemovePanzerwerferReloadBonus()
{
	if (not bM_IsPanzerwerferReloadBonusRegistered)
	{
		return;
	}
	bM_IsPanzerwerferReloadBonusRegistered = false;
	UWorld* World = GetWorld();
	UPanzerwerferReloadBonusSubsystem* BonusSubsystem = IsValid(World)
		                                                    ? World->GetSubsystem<UPanzerwerferReloadBonusSubsystem>()
		                                                    : nullptr;
	if (not IsValid(BonusSubsystem))
	{
		// The world is tearing down: its Panzerwerfers go with it.
		return;
	}
	BonusSubsystem->UnregisterBonusSource(this);
}

void ABuildingExpansion::ApplySchuerzenRackBonus()
{
	// Already registered (an unpacked or rebuilt expansion), or this expansion grants no skirts.
	if (bM_IsSchuerzenRackBonusRegistered || not bM_TrainedTanksGetSchuerzen)
	{
		return;
	}
	UWorld* World = GetWorld();
	USchuerzenRackBonusSubsystem* BonusSubsystem = IsValid(World)
		                                               ? World->GetSubsystem<USchuerzenRackBonusSubsystem>()
		                                               : nullptr;
	AActor* const Factory = GetBuildingExpansionOwnerActor();
	if (not IsValid(BonusSubsystem) || not IsValid(Factory))
	{
		RTSFunctionLibrary::ReportError("Expansion grants Schuerzen to trained tanks but there is no bonus subsystem or"
			" no owning building.\n Expansion: " + GetName() + "\n Owner: " + GetNameSafe(Factory) +
			"\n At function ABuildingExpansion::ApplySchuerzenRackBonus");
		return;
	}
	BonusSubsystem->RegisterBonusSource(this, Factory);
	bM_IsSchuerzenRackBonusRegistered = true;
}

void ABuildingExpansion::RemoveSchuerzenRackBonus()
{
	if (not bM_IsSchuerzenRackBonusRegistered)
	{
		return;
	}
	bM_IsSchuerzenRackBonusRegistered = false;
	UWorld* World = GetWorld();
	USchuerzenRackBonusSubsystem* BonusSubsystem = IsValid(World)
		                                               ? World->GetSubsystem<USchuerzenRackBonusSubsystem>()
		                                               : nullptr;
	if (not IsValid(BonusSubsystem))
	{
		// The world is tearing down.
		return;
	}
	BonusSubsystem->UnregisterBonusSource(this);
}

AActor* ABuildingExpansion::GetBuildingExpansionOwnerActor() const
{
	UObject* OwnerObject = M_Owner.GetObject();
	if (const UActorComponent* OwnerComponent = Cast<UActorComponent>(OwnerObject))
	{
		return OwnerComponent->GetOwner();
	}
	return Cast<AActor>(OwnerObject);
}

UResourceDropOff* ABuildingExpansion::GetOwnerResourceDropOff() const
{
	UObject* OwnerObject = M_Owner.GetObject();
	const AActor* OwnerActor = Cast<AActor>(OwnerObject);
	if (const UActorComponent* OwnerComponent = Cast<UActorComponent>(OwnerObject))
	{
		OwnerActor = OwnerComponent->GetOwner();
	}
	if (not IsValid(OwnerActor))
	{
		return nullptr;
	}
	return OwnerActor->FindComponentByClass<UResourceDropOff>();
}

void ABuildingExpansion::SpawnBuildingAttachments()
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (not EnsureWorldIsValid(World, "ABuildingExpansion::SpawnBuildingAttachments"))
	{
		return;
	}
	for (const auto& [ActorToSpawn, SocketName, Scale] : M_BuildingAttachments)
	{
		if (not ActorToSpawn)
		{
			continue;
		}
		// Attempt to get the transform of the specified socket
		FTransform SocketTransform;
		if (not BuildingMeshComponent->DoesSocketExist(SocketName) ||
			not(SocketTransform = BuildingMeshComponent->GetSocketTransform(SocketName,
			                                                                ERelativeTransformSpace::RTS_World)).
			IsValid())
		{
			continue;
		}

		// Spawn the actor at the socket's location and orientation
		AActor* SpawnedActor = World->SpawnActor<AActor>(ActorToSpawn,
		                                                 SocketTransform.GetLocation(),
		                                                 SocketTransform.GetRotation().Rotator());
		if (not SpawnedActor)
		{
			continue;
		}
		// Attach it to the BuildingMeshComponent at the specified socket
		SpawnedActor->AttachToComponent(BuildingMeshComponent,
		                                FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		                                SocketName);
		SpawnedActor->SetActorScale3D(Scale);
		M_SpawnedAttachments.Add(SpawnedActor);
	}
}

void ABuildingExpansion::DestroyBuildingAttachments()
{
	// Detach the batch before attachment EndPlay callbacks can change it.
	TArray<TWeakObjectPtr<AActor>> AttachmentsToDestroy;
	Swap(AttachmentsToDestroy, M_SpawnedAttachments);
	// Iterate over all the spawned attachment actors and destroy them
	for (const TWeakObjectPtr<AActor> SpawnedActor : AttachmentsToDestroy)
	{
		if (not SpawnedActor.IsValid())
		{
			continue;
		}
		SpawnedActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		if (not SpawnedActor.IsValid())
		{
			continue;
		}
		SpawnedActor->Destroy();
	}
}

void ABuildingExpansion::PrepareForStandaloneConstruction()
{
	M_StatusBuildingExpansion = EBuildingExpansionStatus::BXS_LookingForPlacement;
}

bool ABuildingExpansion::GetIsStanding() const
{
	switch (M_StatusBuildingExpansion)
	{
	case EBuildingExpansionStatus::BXS_LookingForPlacement:
	case EBuildingExpansionStatus::BXS_BeingBuild:
	case EBuildingExpansionStatus::BXS_PackedUp:
	case EBuildingExpansionStatus::BXS_LookingForUnpackingLocation:
	case EBuildingExpansionStatus::BXS_BeingUnpacked:
		return false;
	default:
		// Built, being packed up (still works until packed), or never constructed through an owner:
		// expansions placed in a level or spawned finished keep their initial status.
		return true;
	}
}

bool ABuildingExpansion::GetCanMountedWeaponsEngage() const
{
	switch (M_StatusBuildingExpansion)
	{
	case EBuildingExpansionStatus::BXS_LookingForPlacement:
	case EBuildingExpansionStatus::BXS_BeingBuild:
	case EBuildingExpansionStatus::BXS_BeingPackedUp:
	case EBuildingExpansionStatus::BXS_PackedUp:
	case EBuildingExpansionStatus::BXS_LookingForUnpackingLocation:
	case EBuildingExpansionStatus::BXS_BeingUnpacked:
		return false;
	default:
		// Built, or never constructed through an owner: expansions placed in a level, dropped or spawned finished
		// keep their initial status and fight right away.
		return true;
	}
}

void ABuildingExpansion::DisableWeaponsIfUnfinished()
{
	if (GetCanMountedWeaponsEngage())
	{
		return;
	}
	DisableAllWeapons();
}

void ABuildingExpansion::SetStatusAndPropagateToOwner(const EBuildingExpansionStatus NewStatus)
{
	M_StatusBuildingExpansion = NewStatus;
	// Networked match: the clients' copies follow the status. Returns at once in a standalone game.
	FRTSNetRuntimeActorNotes::NoteLookChanged(this);
	DisableWeaponsIfUnfinished();
	// Propagate status change to the owner and to the UI if needed.
	if (M_Owner)
	{
		M_Owner->UpdateExpansionData(this);
	}
}

void ABuildingExpansion::OnNewConstructionLocationPropagateStatus(const EBuildingExpansionStatus NewStatus,
                                                                  const FRotator& NewRotation,
                                                                  const FName& NewSocketName)
{
	M_StatusBuildingExpansion = NewStatus;
	// Networked match: the clients' copies follow the status. Returns at once in a standalone game.
	FRTSNetRuntimeActorNotes::NoteLookChanged(this);
	DisableWeaponsIfUnfinished();
	// Propagate status change to the owner and to the UI if needed.
	if (M_Owner)
	{
		M_Owner->OnBxpConstructionStartUpdateExpansionData(
			this,
			NewRotation,
			NewSocketName);
	}
}

void ABuildingExpansion::CacheOriginalMaterials()
{
	ResetCachedMaterials();
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	for (int32 i = 0; i < BuildingMeshComponent->GetNumMaterials(); ++i)
	{
		M_CachedOriginalMaterials.Add(BuildingMeshComponent->GetMaterial(i));
	}
}

void ABuildingExpansion::ApplyConstructionMaterial() const
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	if (not GetIsValidConstructionAnimationMaterial())
	{
		return;
	}
	for (int32 i = 0; i < BuildingMeshComponent->GetNumMaterials(); ++i)
	{
		BuildingMeshComponent->SetMaterial(i, M_ConstructionAnimationMaterial);
	}
}

void ABuildingExpansion::ApplyCachedMaterials()
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	if (M_StatusBuildingExpansion == EBuildingExpansionStatus::BXS_BeingPackedUp)
	{
		if (M_MaterialIndex < 0)
		{
			FinishReapplyingMaterials();
			return;
		}
		if (not GetIsValidConstructionAnimationMaterial())
		{
			FinishReapplyingMaterials();
			return;
		}
		BuildingMeshComponent->SetMaterial(M_MaterialIndex, M_ConstructionAnimationMaterial);
		CreateSmokeSystems(M_AmountSmokes + FMath::RandRange(-1, 2));
		M_MaterialIndex--;
	}
	else if (M_MaterialIndex < M_CachedOriginalMaterials.Num())
	{
		if (BuildingMeshComponent)
		{
			BuildingMeshComponent->SetMaterial(M_MaterialIndex, M_CachedOriginalMaterials[M_MaterialIndex]);
			CreateSmokeSystems(M_AmountSmokes + FMath::RandRange(-1, 2));
			M_MaterialIndex++;
		}
	}
	else
	{
		FinishReapplyingMaterials();
	}
}

void ABuildingExpansion::FinishReapplyingMaterials()
{
	const UWorld* World = GetWorld();
	if (not EnsureWorldIsValid(World, "ABuildingExpansion::FinishReapplyingMaterials"))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(MaterialReapplyTimerHandle);
	// Empty the cached materials and reset the index.
	ResetCachedMaterials();
	if (M_StatusBuildingExpansion == EBuildingExpansionStatus::BXS_BeingBuild ||
		M_StatusBuildingExpansion == EBuildingExpansionStatus::BXS_BeingUnpacked)
	{
		// We played a construction animation, finish the building.
		OnFinishedExpansionConstruction();
	}
}

void ABuildingExpansion::ResetCachedMaterials()
{
	M_CachedOriginalMaterials.Empty();
	M_MaterialIndex = 0;
}

void ABuildingExpansion::CreateSmokeSystems(const int AmountSystemsToSpawn) const
{
	const FVector BaseLocation = GetActorLocation();
	const FVector BaseScale = FVector(1.f, 1.f, 1.f);
	for (int i = 0; i < AmountSystemsToSpawn; ++i)
	{
		// Randomly select a location within the radius of the building expansion
		FVector RandomLocationRadius = BaseLocation + FVector(FMath::RandRange(-M_SmokeRadius, M_SmokeRadius),
		                                                      FMath::RandRange(-M_SmokeRadius, M_SmokeRadius),
		                                                      0);
		// With 20% variability in scale.
		FVector RandomScale = BaseScale + FVector(FMath::RandRange(-0.2f, 0.2f),
		                                          FMath::RandRange(-0.2f, 0.2f),
		                                          FMath::RandRange(-0.2f, 0.2f));
		// Rotate away from the center of the building expansion.
		CreateRandomSmokeSystemAtTransform(FTransform(
			FQuat(UKismetMathLibrary::FindLookAtRotation(BaseLocation, RandomLocationRadius)),
			RandomLocationRadius, RandomScale));
	}
}

void ABuildingExpansion::CreateRandomSmokeSystemAtTransform(const FTransform Transform) const
{
	UWorld* World = GetWorld();
	if (M_SmokeSystems.Num() == 0 || not World)
	{
		// No smoke systems are available
		return;
	}

	// Randomly select a smoke system from the array
	UNiagaraSystem* SelectedSystem = M_SmokeSystems[FMath::RandRange(0, M_SmokeSystems.Num() - 1)];
	if (not SelectedSystem)
	{
		RTSFunctionLibrary::ReportError("Selected an invalid smoke system! \n Actor: " + GetName());
		return;
	}
	// Spawn the system at the transform's location, using its rotation
	UNiagaraComponent* NiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		World, SelectedSystem, Transform.GetLocation(), Transform.GetRotation().Rotator(),
		Transform.GetScale3D(), true, true, ENCPoolMethod::AutoRelease, true);
}

void ABuildingExpansion::StartConstructionAnimation(
	const float BuildingTime,
	const bool bCacheOriginalMaterials)
{
	if (bCacheOriginalMaterials)
	{
		// Cache the original materials of the building mesh.
		CacheOriginalMaterials();
	}
	// Applies construction materials to all slots.
	ApplyConstructionMaterial();

	if (GetIsValidProgressBarWidget())
	{
		// Start the progress bar.
		M_ProgressBarWidget->StartProgressBar(BuildingTime);
	}
	// Start timer to reapply original materials.
	const int32 CachedMaterialCount = M_CachedOriginalMaterials.Num();
	if (CachedMaterialCount == 0)
	{
		StartFinishMaterialsTimer(BuildingTime);
		return;
	}
	const float Interval = BuildingTime / CachedMaterialCount;
	StartAnimationTimer(Interval, true);
}

void ABuildingExpansion::StartAnimationTimer(const float Interval, const bool bStartAtMaterialZero)
{
	M_MaterialIndex = bStartAtMaterialZero ? 0 : M_CachedOriginalMaterials.Num() - 1;
	CreateSmokeSystems(2);
	const UWorld* World = GetWorld();
	if (not EnsureWorldIsValid(World, "ABuildingExpansion::StartAnimationTimer"))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(MaterialReapplyTimerHandle);
	if (Interval <= 0.f)
	{
		FinishReapplyingMaterials();
		return;
	}

	World->GetTimerManager().SetTimer(MaterialReapplyTimerHandle, this,
	                                  &ABuildingExpansion::ApplyCachedMaterials,
	                                  Interval, true);
}

void ABuildingExpansion::OnBxpStandAlone()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	for (const auto Turret : M_TTurrets)
	{
		if (Turret.IsValid())
		{
			Turret->SetAutoEngageTargets(false);
		}
	}
}

void ABuildingExpansion::SetAllTurretsDisabled()
{
	for (auto EachTurret : M_TTurrets)
	{
		if (EachTurret.IsValid())
		{
			EachTurret->DisableTurret();
		}
	}
}

void ABuildingExpansion::SetMeshToBuildingMesh()
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	if (not GetIsValidBuildingMesh())
	{
		return;
	}
	// Set the new static mesh
	BuildingMeshComponent->SetStaticMesh(M_BuildingMesh);
	FBuildingExpansionNavFootprint::RefreshAfterMeshChange(*this);

	// Now ensure the materials of the new building mesh are applied correctly
	int32 NumMaterials = M_BuildingMesh->GetStaticMaterials().Num();
	// Get the number of materials in the building mesh
	for (int32 i = 0; i < NumMaterials; ++i)
	{
		if (UMaterialInterface* BuildingMaterial = M_BuildingMesh->GetMaterial(i))
		{
			// Apply each material of the building mesh to the corresponding material slot
			BuildingMeshComponent->SetMaterial(i, BuildingMaterial);
		}
	}
	for (int32 Slot = 0; Slot < M_AuthoredBuildingMaterials.Num() && Slot < NumMaterials; ++Slot)
	{
		if (UMaterialInterface* AuthoredMaterial = M_AuthoredBuildingMaterials[Slot])
		{
			BuildingMeshComponent->SetMaterial(Slot, AuthoredMaterial);
		}
	}
}

void ABuildingExpansion::OnInit_CacheAuthoredBuildingMaterials()
{
	M_AuthoredBuildingMaterials.Reset();
	if (not GetIsValidBuildingMeshComponent() || BuildingMeshComponent->GetStaticMesh() != M_BuildingMesh)
	{
		return;
	}
	for (int32 Slot = 0; Slot < BuildingMeshComponent->GetNumMaterials(); ++Slot)
	{
		M_AuthoredBuildingMaterials.Add(BuildingMeshComponent->GetMaterial(Slot));
	}
}

void ABuildingExpansion::SetMeshToConstructionMesh()
{
	// Set the construction mesh back on the building expansion.
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	if (not GetIsValidConstructionMesh())
	{
		return;
	}
	BuildingMeshComponent->SetStaticMesh(M_ConstructionMesh);
	FBuildingExpansionNavFootprint::RefreshAfterMeshChange(*this);

	// Ensure that the construction materials are applied correctly
	int32 NumMaterials = M_ConstructionMesh->GetStaticMaterials().Num();
	// Get the number of materials in the construction mesh
	for (int32 i = 0; i < NumMaterials; ++i)
	{
		UMaterialInterface* ConstructionMaterial = M_ConstructionMesh->GetMaterial(i);
		if (ConstructionMaterial)
		{
			// Apply each material of the construction mesh to the corresponding material slot
			BuildingMeshComponent->SetMaterial(i, ConstructionMaterial);
		}
	}
}

bool ABuildingExpansion::EnsureWorldIsValid(const UWorld* World, const FString& FunctionName) const
{
	if (not IsValid(World))
	{
		return false;
	}
	return true;
}

bool ABuildingExpansion::DidKillTargetActorOrTargetNoLongerValid(AActor* TargetActor, AActor* KilledActor)
{
	if (TargetActor != nullptr && TargetActor == KilledActor)
	{
		// The target was destroyed.
		return true;
	}
	return not RTSFunctionLibrary::RTSIsValid(TargetActor);
}

bool ABuildingExpansion::GetIsValidBuildingMeshComponent() const
{
	if (IsValid(BuildingMeshComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"BuildingMeshComponent",
		"GetIsValidBuildingMeshComponent",
		this);
	return false;
}

bool ABuildingExpansion::GetIsValidProgressBarWidget() const
{
	if (M_ProgressBarWidget.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_ProgressBarWidget",
		"GetIsValidProgressBarWidget",
		this);
	return false;
}

bool ABuildingExpansion::GetIsValidConstructionMesh() const
{
	if (IsValid(M_ConstructionMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_ConstructionMesh",
		"GetIsValidConstructionMesh",
		this);
	return false;
}

bool ABuildingExpansion::GetIsValidBuildingMesh() const
{
	if (IsValid(M_BuildingMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_BuildingMesh",
		"GetIsValidBuildingMesh",
		this);
	return false;
}

bool ABuildingExpansion::GetIsValidConstructionAnimationMaterial() const
{
	if (IsValid(M_ConstructionAnimationMaterial))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_ConstructionAnimationMaterial",
		"GetIsValidConstructionAnimationMaterial",
		this);
	return false;
}

void ABuildingExpansion::StartFinishMaterialsTimer(const float TotalTime)
{
	const UWorld* World = GetWorld();
	if (not EnsureWorldIsValid(World, "ABuildingExpansion::StartFinishMaterialsTimer"))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(MaterialReapplyTimerHandle);
	if (TotalTime <= 0.f)
	{
		FinishReapplyingMaterials();
		return;
	}
	World->GetTimerManager().SetTimer(MaterialReapplyTimerHandle, this,
	                                  &ABuildingExpansion::FinishReapplyingMaterials,
	                                  TotalTime, false);
}

void ABuildingExpansion::OnTurretTargetDestroyed(ACPPTurretsMaster* CallingTurret, AActor* DestroyedActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not IsValid(CallingTurret))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "CallingTurret",
		                                             "ABuildingExpansion::OnTurretTargetDestroyed");
		return;
	}
	const UCommandData* CommandData = GetIsValidCommandData();
	if (CommandData == nullptr)
	{
		return;
	}

	if (CommandData->GetCurrentActiveCommand() == EAbilityID::IdAttack)
	{
		if (DidKillTargetActorOrTargetNoLongerValid(M_TargetActor, DestroyedActor))
		{
			// The target was destroyed, so we can stop the attack command; will auto engage all turrets.
			DoneExecutingCommand(EAbilityID::IdAttack);
			return;
		}
		// The turret killed an actor that was not the main target.
		CallingTurret->SetEngageSpecificTarget(M_TargetActor);
		return;
	}
	// No attack command active, so turret can auto engage.
	CallingTurret->SetAutoEngageTargets(true);
}

void ABuildingExpansion::OnHullWeaponKilledActor(UHullWeaponComponent* CallingHullWeapon, AActor* DestroyedActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidHullWeapon(CallingHullWeapon))
	{
		return;
	}
	const UCommandData* CommandData = GetIsValidCommandData();
	if (CommandData == nullptr)
	{
		return;
	}

	if (CommandData->GetCurrentlyActiveCommandType() == EAbilityID::IdAttack)
	{
		if (M_TargetActor == DestroyedActor)
		{
			// The target was destroyed, so we can stop the attack command.
			DoneExecutingCommand(EAbilityID::IdAttack);
			return;
		}
		if (RTSFunctionLibrary::RTSIsValid(M_TargetActor))
		{
			// The turret killed an actor that was not the main target.
			CallingHullWeapon->SetEngageSpecificTarget(M_TargetActor);
		}
		else
		{
			// The target was destroyed, so we can stop the attack command; will auto engage all turrets.
			DoneExecutingCommand(EAbilityID::IdAttack);
		}
	}
	else
	{
		// No attack command active, so turret can auto engage.
		CallingHullWeapon->SetAutoEngageTargets(true);
	}
}

void ABuildingExpansion::OnInitBuildingExpansion_SetupCollision(const bool bLetBuildingComponentAffectNavmesh) const
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	int32 OwningPlayer = RTSComponent->GetOwningPlayer();
	FRTS_CollisionSetup::SetupBuildingExpansionCollision(BuildingMeshComponent, OwningPlayer,
	                                                     bLetBuildingComponentAffectNavmesh);
}

#if RTS_WITH_MAP_TESTS
void ABuildingExpansion::MapTest_CheckGuestExpansionAbilities()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	const EBuildingExpansionType Subtype = RTSComponent->GetSubtypeAsBxpSubtype();
	if (Subtype == EBuildingExpansionType::BXT_Invalid)
	{
		// Some Blueprints first supply their subtype in BeginPlay.
		return;
	}
	if (not IsValid(GetWorld()->GetGameState<ACPPGameState>()) || not FRTSPlayers::HasMatchRoles())
	{
		RTSFunctionLibrary::ReportError(TEXT("Guest expansion initialized before its state and seats: ") + GetName());
		return;
	}
	const FBxpData Expected = GetBxpData(Subtype, this);
	if (GetUnitAbilities() != FAbilityHelpers::ExtractAbilityIdsFromEntries(Expected.Abilities))
	{
		RTSFunctionLibrary::ReportError(TEXT("Guest expansion ability slots differ from the owner table: ") + GetName());
	}
}
#endif

void ABuildingExpansion::PostInit_SetupAbilities()
{
	URTSComponent* RTSComp = GetRTSComponent();
	if (not IsValid(RTSComp))
	{
		RTSFunctionLibrary::ReportError("No valid RTS Comp in bxp!");
		return;
	}
	if (RTSComp->GetUnitType() != EAllUnitType::UNType_BuildingExpansion)
	{
		RTSFunctionLibrary::ReportError(
			"Cannot init abililties for building expansion: " + GetClass()->GetName() +
			"\n Building expansion is not of type BuildingExpansion. \n Ensure the building expansion is spawned correctly.");
		return;
	}
	bool bIsValidData = false;
	const EBuildingExpansionType MyBxpType = RTSComp->GetSubtypeAsBxpSubtype();
	if (MyBxpType == EBuildingExpansionType::BXT_Invalid)
	{
		// Blueprints that do not set their subtype in BP_PostInit_SetupRTSSubtype (all Soviet expansions, placed or
		// built) learn it in InitBuildingExpansion, which sets the abilities from the same data.
		return;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		if (const ACPPGameState* const State = FRTS_Statics::GetGameState(this))
		{
			InitAbilityArray(State->GetBxpDataOfPlayer(RTSComp->GetOwningPlayer(), MyBxpType, this).Abilities);
			bIsValidData = true;
		}
	}
	else if (FRTSPlayers::IsHumanPlayer(RTSComp->GetOwningPlayer()))
	{
		const FBxpData BxpData = FRTS_Statics::BP_GetPlayerBxpData(MyBxpType,
		                                                           this, bIsValidData);
		InitAbilityArray(BxpData.Abilities);
	}
	else
	{
		const FBxpData BxpData = FRTS_Statics::BP_GetEnemyBxpData(MyBxpType,
		                                                          this, bIsValidData);
		InitAbilityArray(BxpData.Abilities);
	}
	if (not bIsValidData)
	{
		RTSFunctionLibrary::ReportError("Could not get valid data for buiding expansion when setting the abilities"
			"\n in function ABuildingExpansion::BeginPlay_NextFrameInitAbilities"
			"\n for expansion: " + GetName() +
			"\n Ensure the data is set correctly in the GameState");
	}
}

EBuildingExpansionResourceConversionState ABuildingExpansion::GetSavedResourceConversionState() const
{
	if (not M_Owner)
	{
		return EBuildingExpansionResourceConversionState::Uninitialized;
	}

	for (const FBuildingExpansionItem& ExpansionItem : M_Owner->GetBuildingExpansions())
	{
		if (ExpansionItem.Expansion == this)
		{
			return ExpansionItem.ResourceConversionState;
		}
	}

	return EBuildingExpansionResourceConversionState::Uninitialized;
}

void ABuildingExpansion::SetSavedResourceConversionState(
	const EBuildingExpansionResourceConversionState ResourceConversionState) const
{
	if (not M_Owner)
	{
		return;
	}

	for (FBuildingExpansionItem& ExpansionItem : M_Owner->GetBuildingExpansions())
	{
		if (ExpansionItem.Expansion != this)
		{
			continue;
		}

		ExpansionItem.ResourceConversionState = ResourceConversionState;
		return;
	}
}

void ABuildingExpansion::DebugDisplayMessage(const FString& Message) const
{
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::DisplayNotification(FText::FromString(Message));
	}
}

void ABuildingExpansion::AttemptAttachSpawnSystem(const FSwapToDestroyedMesh& CollapseParameters,
                                                  UNiagaraSystem* AttachSystem)
{
	if (not IsValid(AttachSystem))
	{
		return;
	}
	// Create component to attach the system to
	const auto NiagaraComponent = NewObject<UNiagaraComponent>(this);
	if (not IsValid(NiagaraComponent))
	{
		RTSFunctionLibrary::ReportError("Failed to create niagara attach system for destructable actor: " + GetName());
		return;
	}
	// attach wiht offset here.
	NiagaraComponent->SetAsset(AttachSystem);
	NiagaraComponent->AttachToComponent(CollapseParameters.ComponentToSwapOn,
	                                    FAttachmentTransformRules::KeepRelativeTransform);
	// Start system
	NiagaraComponent->Activate();
}

void ABuildingExpansion::PostInit_CreateDeployAnimation()
{
	const UWorld* World = GetWorld();
	if (not IsValid(DeployAnimationData) || not IsValid(World) || not World->IsGameWorld())
	{
		return;
	}
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	M_DeployMeshComponent = NewObject<UStaticMeshComponent>(this, TEXT("DeployAnimationMesh"), RF_Transient);
	M_DeployMeshComponent->SetupAttachment(BuildingMeshComponent);
	M_DeployMeshComponent->RegisterComponent();
	M_DeployAnimationComponent = NewObject<UNomadicDeployAnimationComponent>(this, TEXT("DeployAnimation"),
	                                                                         RF_Transient);
	M_DeployAnimationComponent->RegisterComponent();
	M_DeployAnimationComponent->InitDeployAnimation(BuildingMeshComponent, M_DeployMeshComponent,
	                                                DeployAnimationData);
}

bool ABuildingExpansion::GetUsesDeployAnimation() const
{
	return not bM_IsFieldDefense && IsValid(M_DeployAnimationComponent) &&
		M_DeployAnimationComponent->GetHasDeployAnimation();
}

void ABuildingExpansion::AddBehavioursWhenBuilt()
{
	if (BehavioursWhenBuilt.IsEmpty() || not GetIsValidBehaviourComponent())
	{
		return;
	}
	for (const TSubclassOf<UBehaviour>& BehaviourClass : BehavioursWhenBuilt)
	{
		if (not BehaviourClass || IsValid(BehaviourComponent->GetBehaviourByClass(BehaviourClass)))
		{
			continue;
		}
		BehaviourComponent->AddBehaviour(BehaviourClass);
	}
}

bool ABuildingExpansion::GetFieldDefenseUsesDeployAnimation() const
{
	return bM_IsFieldDefense && IsValid(M_DeployAnimationComponent) &&
		M_DeployAnimationComponent->GetHasDeployAnimation();
}

void ABuildingExpansion::StartFieldDefenseDeployAnimation()
{
	SetMeshToBuildingMesh();
	// The building mesh keeps its collision but is not drawn while the deploy mesh animates.
	BuildingMeshComponent->SetVisibility(false);
	constexpr float NewConstructionProgress = 0.f;
	constexpr bool bTowardBuilt = true;
	M_DeployAnimationComponent->PlayFromProgress(
		NewConstructionProgress, bTowardBuilt, M_BuildingTime,
		FOnNomadicDeployAnimationFinished::CreateUObject(this, &ABuildingExpansion::OnFieldDefenseDeployReachedEnd));
	// Nothing moves until the queue reports progress.
	M_DeployAnimationComponent->SetProgressCap(NewConstructionProgress);
}

void ABuildingExpansion::SyncFieldDefenseDeployAnimation(const float ConstructionProgress,
                                                         const float TotalConstructionTime, const bool bIsPaused)
{
	// The queue syncs about once a second: the deploy may run this far ahead of the last sync.
	constexpr float LeadSeconds = 1.25f;
	// Further behind than this (a resumed or reloaded construction), the deploy jumps to the queue's progress.
	constexpr float MaxLagSeconds = 2.f;
	const float ShownProgress = M_DeployAnimationComponent->GetProgress();
	if (not M_DeployAnimationComponent->GetIsPlaying() ||
		(ConstructionProgress - ShownProgress) * TotalConstructionTime > MaxLagSeconds)
	{
		if (ShownProgress >= 1.f && not M_DeployAnimationComponent->GetIsPlaying())
		{
			// Reached the end already; the building mesh shows until the queue finishes.
			return;
		}
		constexpr bool bTowardBuilt = true;
		M_DeployAnimationComponent->PlayFromProgress(
			FMath::Max(ShownProgress, ConstructionProgress), bTowardBuilt, TotalConstructionTime,
			FOnNomadicDeployAnimationFinished::CreateUObject(this,
			                                                 &ABuildingExpansion::OnFieldDefenseDeployReachedEnd));
	}
	const float LeadProgress = bIsPaused ? ShownProgress : ConstructionProgress + LeadSeconds / TotalConstructionTime;
	M_DeployAnimationComponent->SetProgressCap(FMath::Min(LeadProgress, 1.f));
}

void ABuildingExpansion::OnFieldDefenseDeployReachedEnd()
{
	if (GetIsValidBuildingMeshComponent())
	{
		BuildingMeshComponent->SetVisibility(true);
	}
}

void ABuildingExpansion::FinishFieldDefenseDeployAnimation()
{
	M_DeployAnimationComponent->StopAndHide();
	if (GetIsValidBuildingMeshComponent())
	{
		BuildingMeshComponent->SetVisibility(true);
	}
}

void ABuildingExpansion::StartDeployAnimationConstruction(const float StartProgress)
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	bM_DeployPackUpInterruptedConstruction = false;
	if (GetIsValidProgressBarWidget())
	{
		M_ProgressBarWidget->SyncProgressBar(M_BuildingTime, StartProgress * M_BuildingTime, false);
	}
	// The building mesh keeps its collision but is not drawn while the deploy mesh animates.
	BuildingMeshComponent->SetVisibility(false);
	constexpr bool bTowardBuilt = true;
	M_DeployAnimationComponent->PlayFromProgress(
		StartProgress, bTowardBuilt, M_BuildingTime,
		FOnNomadicDeployAnimationFinished::CreateUObject(this,
		                                                 &ABuildingExpansion::OnDeployAnimationConstructionFinished));
	if (M_PaidConstruction.GetIsStarted())
	{
		// Holds at what is paid for; each paid second raises the cap.
		PaidConstruction_SyncProgress(M_PaidConstruction.GetIsActive());
	}
}

void ABuildingExpansion::StartDeployAnimationPackUp(const float TotalTime)
{
	if (not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	SetAllTurretsDisabled();
	float StartProgress = 1.f;
	if (M_StatusBuildingExpansion == EBuildingExpansionStatus::BXS_Built)
	{
		ScheduleAttachmentRemovalForPackUp(TotalTime);
	}
	else
	{
		// Packed during its construction: the deploy reverses from where it is and a cancelled pack-up resumes it.
		bM_DeployPackUpInterruptedConstruction = true;
		StartProgress = M_DeployAnimationComponent->GetProgress();
		if (GetIsValidProgressBarWidget())
		{
			M_ProgressBarWidget->StopProgressBar();
		}
	}
	SetMeshToConstructionMesh();
	BuildingMeshComponent->SetVisibility(false);
	SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_BeingPackedUp);
	constexpr bool bTowardBuilt = false;
	M_DeployAnimationComponent->PlayFromProgress(
		StartProgress, bTowardBuilt, TotalTime,
		FOnNomadicDeployAnimationFinished::CreateUObject(this, &ABuildingExpansion::OnDeployAnimationPackUpFinished));
	OnBxpPackingUp.Broadcast();
	if (bM_DeployPackUpInterruptedConstruction)
	{
		// Nothing the blueprint shows at the end of construction stands yet.
		BP_OnStartPackUpBxp();
	}
}

void ABuildingExpansion::CancelDeployAnimationPackUp()
{
	if (bM_DeployPackUpInterruptedConstruction)
	{
		// This bxp was packed while being built: continue the construction from the progress the pack-up left.
		SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_BeingBuild);
		StartDeployAnimationConstruction(M_DeployAnimationComponent->GetProgress());
		OnBxpCancelPackingUp.Broadcast();
		// Not the cancelled-pack-up event: blueprints show their turrets / extra meshes there, which must stay hidden
		// until the resumed construction finishes.
		BP_OnStartBxpConstruction();
		return;
	}
	const bool bAttachmentsStillStand = CancelPendingAttachmentRemoval();
	M_DeployAnimationComponent->StopAndHide();
	SetMeshToBuildingMesh();
	if (GetIsValidBuildingMeshComponent())
	{
		BuildingMeshComponent->SetVisibility(true);
	}
	if (not bAttachmentsStillStand)
	{
		SpawnBuildingAttachments();
	}
	SetStatusAndPropagateToOwner(EBuildingExpansionStatus::BXS_Built);
	M_VatLoopMeshes.ShowAndRestart(GetWorld());
	CraneRig_ShowAtRest();
	OnBxpCancelPackingUp.Broadcast();
	BP_OnCancelledPackUpBxp();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetTurretsToAutoEngage();
	}
}

void ABuildingExpansion::OnDeployAnimationConstructionFinished()
{
	if (M_StatusBuildingExpansion != EBuildingExpansionStatus::BXS_BeingBuild &&
		M_StatusBuildingExpansion != EBuildingExpansionStatus::BXS_BeingUnpacked)
	{
		return;
	}
	OnFinishedExpansionConstruction();
	if (GetIsValidBuildingMeshComponent())
	{
		BuildingMeshComponent->SetVisibility(true);
	}
}

void ABuildingExpansion::OnDeployAnimationPackUpFinished()
{
	// The deploy mesh hides itself at the end; the owner destroys this bxp in FinishPackUpExpansion.
	bM_DeployPackUpInterruptedConstruction = false;
}

void ABuildingExpansion::StopDeployAnimationForDeath()
{
	if (not IsValid(M_DeployAnimationComponent))
	{
		return;
	}
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PackUpAttachmentRemovalTimerHandle);
	}
	M_DeployAnimationComponent->StopAndHide();
	if (IsValid(BuildingMeshComponent))
	{
		BuildingMeshComponent->SetVisibility(true);
	}
}

void ABuildingExpansion::ScheduleAttachmentRemovalForPackUp(const float TotalTime)
{
	// As on the nomadic buildings: the deploy's cover smoke at progress 1 fires when the pack-up starts and needs a
	// moment to build up; only then do the attachments go and the blueprint hides its turrets / extra meshes.
	constexpr float AttachmentRemovalPackUpFraction = 0.03f;
	constexpr float MinCoverSmokeBuildUpSeconds = 0.35f;
	constexpr float MaxPackUpFractionForRemoval = 0.5f;
	UWorld* World = GetWorld();
	const float RemovalDelaySeconds = FMath::Min(
		FMath::Max(TotalTime * AttachmentRemovalPackUpFraction, MinCoverSmokeBuildUpSeconds),
		TotalTime * MaxPackUpFractionForRemoval);
	if (not IsValid(World) || RemovalDelaySeconds <= 0.f)
	{
		OnPackUpCoverSmokeStands();
		return;
	}
	World->GetTimerManager().SetTimer(M_PackUpAttachmentRemovalTimerHandle, this,
	                                  &ABuildingExpansion::OnPackUpCoverSmokeStands, RemovalDelaySeconds, false);
}

void ABuildingExpansion::OnPackUpCoverSmokeStands()
{
	DestroyBuildingAttachments();
	BP_OnStartPackUpBxp();
}

bool ABuildingExpansion::CancelPendingAttachmentRemoval()
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	FTimerManager& TimerManager = World->GetTimerManager();
	const bool bWasPending = TimerManager.IsTimerActive(M_PackUpAttachmentRemovalTimerHandle);
	TimerManager.ClearTimer(M_PackUpAttachmentRemovalTimerHandle);
	return bWasPending;
}

// ----------------------------- Veterancy (weapon pits and bunkers) --------------------------

int32 ABuildingExpansion::GetExperienceWorth() const
{
	// Without veterancy the expansion is no fighting position and is worth nothing; the interface's own version
	// reports an error for a missing component.
	return IsValid(M_ExperienceComponent) ? FMath::RoundToInt(M_ExperienceComponent->GetExperienceWorth()) : 0;
}

void ABuildingExpansion::BeginPlay_SetupVeterancy()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->IsGameWorld())
	{
		return;
	}
	// Listed defenses, and unlisted expansions whose Blueprint armed them in its BeginPlay; the others try again when
	// their construction finishes or at their first kill.
	TryEnsureVeterancy();
}

bool ABuildingExpansion::TryEnsureVeterancy()
{
	if (IsValid(M_ExperienceComponent))
	{
		return M_ExperienceComponent->GetLevelCount() > 0;
	}
	EBxpVeterancyClass VeterancyClass = FBxpVeterancy::GetVeterancyClass(M_BuildingExpansionType);
	if (VeterancyClass == EBxpVeterancyClass::None)
	{
		if (not GetHasAnyWeapon())
		{
			return false;
		}
		VeterancyClass = EBxpVeterancyClass::Medium;
	}
	M_ExperienceComponent = NewObject<URTSExperienceComp>(this, TEXT("ExperienceComponent"));
	if (not IsValid(M_ExperienceComponent))
	{
		return false;
	}
	AddInstanceComponent(M_ExperienceComponent);
	M_ExperienceComponent->RegisterComponent();
	M_ExperienceComponent->InitBuildingExpansionExperience(
		TScriptInterface<IExperienceInterface>(this),
		FBxpVeterancy::GetExperienceLevels(VeterancyClass),
		FBxpVeterancy::GetExperienceWorth(VeterancyClass),
		static_cast<int8>(GetOwningPlayer()));
	return M_ExperienceComponent->GetLevelCount() > 0;
}

bool ABuildingExpansion::GetHasAnyWeapon() const
{
	return not GetTurrets().IsEmpty() || not GetAllWeapons().IsEmpty();
}

void ABuildingExpansion::OnOwnWeaponKilledActor_GainExperience(AActor* KilledActor)
{
	if (not TryEnsureVeterancy())
	{
		return;
	}
	// Collects the killed unit's worth and levels this expansion up when it reaches the next level.
	IExpOnKilledActor(KilledActor);
}

void ABuildingExpansion::OnUnitLevelUp(const int32 Level, const EVeterancyIconSet IconSetUsed)
{
	if (IsValid(HealthComponent))
	{
		HealthComponent->UpdateRankIcon(Level, IconSetUsed);
	}
	// Guns that share a team weapon's or vehicle's material wear its veterancy camo (DA_VeterancyCamo).
	FRTS_VeterancyCamo::ApplyForLevel(this, Level);
	BP_OnBxpLevelUp(Level);
	// Networked match: the clients' copies show the rank and the camo. Returns at once in a standalone game.
	FRTSNetRuntimeActorNotes::NoteLookChanged(this);
}
