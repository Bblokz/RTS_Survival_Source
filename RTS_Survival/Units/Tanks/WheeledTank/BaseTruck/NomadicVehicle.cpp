// Copyright Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicleNavFootprint.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "TimerManager.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerHQComponent.h"
#include "GameFramework/DamageType.h"
#include "RTS_Survival/FactionSystem/FactionFlags/FRTS_FactionFlags.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpOwnerComp/BuildingExpansionOwnerComp.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Player/CPPController.h"
#include "Components/AudioComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/ExpansionRadius/ExpansionRadiusComp.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationData.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicAttachments/NomadicAttachmentHelpers/FNomadicAttachmentHelpers.h"
#include "RTS_Survival/Buildings/EnergyComponent/EnergyComp.h"
#include "RTS_Survival/GameUI/Healthbar/GarrisonHealthBar/W_GarrisonHealthBar.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/PlayerBuildRadiusManager.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Resources/ResourceStorageOwner/ResourceStorageLevel.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "Sound/SoundCue.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Units/Aircraft/AirBase/AircraftOwnerComp/AircraftOwnerComp.h"
#include "RTS_Survival/Units/Squads/Reinforcement/ReinforcementPoint.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/ConstructionPreview/ConstructionFootprintClearer/FConstructionFootprintClearer.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace NomadicBuildRadiusPrivate
{
	/** @return The build radius manager on the controller of this player; null for a player without player state. */
	UPlayerBuildRadiusManager* GetBuildRadiusManagerOfPlayer(const UObject* WorldContextObject, const int32 Player)
	{
		const ACPPController* Controller = FRTSPlayerStates::GetControllerOfPlayer(WorldContextObject, Player);
		if (not IsValid(Controller))
		{
			return nullptr;
		}
		UPlayerBuildRadiusManager* Manager = Controller->GetPlayerBuildRadiusManager();
		return IsValid(Manager) ? Manager : nullptr;
	}

	/**
	 * @brief Puts the build radius in the manager of its owner and takes it out of the manager that held it, so a
	 * radius only ever counts as build zone for the player that owns the truck.
	 * @param RadiusComp The build radius of the truck.
	 * @param OwningPlayer The owner of the truck.
	 * @param InOutRegisteredWith The manager that holds the radius now; updated to the owner's manager, or reset
	 * when the owner has none.
	 */
	void RegisterBuildRadiusWithOwner(
		const UObject* WorldContextObject,
		UBuildRadiusComp* RadiusComp,
		const int32 OwningPlayer,
		TWeakObjectPtr<UPlayerBuildRadiusManager>& InOutRegisteredWith)
	{
		UPlayerBuildRadiusManager* OwnerManager = GetBuildRadiusManagerOfPlayer(WorldContextObject, OwningPlayer);
		UPlayerBuildRadiusManager* RegisteredWith = InOutRegisteredWith.Get();
		if (RegisteredWith == OwnerManager)
		{
			return;
		}
		if (RegisteredWith)
		{
			RegisteredWith->UnregisterBuildRadiusComponent(RadiusComp);
		}
		if (OwnerManager)
		{
			OwnerManager->RegisterBuildRadiusComponent(RadiusComp);
		}
		InOutRegisteredWith = OwnerManager;
	}
}

ANomadicVehicle::ANomadicVehicle(const FObjectInitializer& ObjectInitializer)
	: ATrackedTankMaster(ObjectInitializer),
	  M_PreviewMesh(NULL),
	  M_BuildingMesh(NULL),
	  M_NomadStatus(ENomadStatus::Truck),
	  M_StaticPreviewMesh(nullptr),
	  M_BuildingTransform(FTransform::Identity),
	  M_ConstructionAnimationMaterial(NULL),
	  M_ConstructionMontageTime(20.f),
	  M_MeshAnimationTime(20.f),
	  M_ConstructionFrames(30.f),
	  M_ConvertToVehicleTime(20.f),
	  M_DesiredTruckUIOffset(FVector::ZeroVector)
{
	M_NomadStatus = ENomadStatus::Truck;
	M_DeployAnimationComponent = CreateDefaultSubobject<UNomadicDeployAnimationComponent>(
		TEXT("DeployAnimationComponent"));
	// The deploy mesh component is created in InitNomadicVehicle: as a native default subobject it would become the
	// actor's root (the blueprint's chassis root is not known yet in this constructor).
	BuildingExpansionComponent = CreateDefaultSubobject<
		UBuildingExpansionOwnerComp>(TEXT("BuildingExpansionComponent"));
	if (!IsValid(BuildingExpansionComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "BuildingExpansionComponent", "ANomadicVehicle");
	}
}

static void DebugSocketsPreCheck(TArray<UStaticMeshSocket*> FoundSockets, TArray<FName> OccupiedSocketNames)
{
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		FString Message = "Before filtering occupied sockets we have:";
		for (auto eachFound : FoundSockets)
		{
			if (not eachFound)
			{
				continue;
			}
			Message += "\n Found Socket Name: " + eachFound->SocketName.ToString();
		}
		Message += "\n\nOccupied Socket Names:";
		for (auto eachOccupied : OccupiedSocketNames)
		{
			Message += "\n Occupied Socket Name: " + eachOccupied.ToString();
		}
		RTSFunctionLibrary::PrintString(Message);
	}
}

static void DebugFreeSockets(TArray<UStaticMeshSocket*> FreeSockets)
{
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		FString Message = "Free sockets found: ";
		for (auto eachFree : FreeSockets)
		{
			if (not eachFree)
			{
				continue;
			}
			Message += "\n Free Socket Name: " + eachFree->SocketName.ToString();
		}
		RTSFunctionLibrary::PrintString(Message);
	}
}

bool ANomadicVehicle::TryGetDropOffSiteTransform(FTransform& OutSite) const
{
	if (not IsValid(GetResourceDropOff()) || bM_IsBeingSold)
	{
		return false;
	}
	const AStaticPreviewMesh* Reservation = M_StaticPreviewMesh.Get();
	if (IsValid(Reservation))
	{
		OutSite = Reservation->GetActorTransform();
		return true;
	}
	if (GetIsInTruckMode() || M_NomadStatus == ENomadStatus::CreatingTruck)
	{
		return false;
	}
	OutSite = M_NomadStatus == ENomadStatus::Building ? GetActorTransform() : M_BuildingTransform;
	return true;
}

void ANomadicVehicle::SetStaticPreviewMesh(AStaticPreviewMesh* NewStaticPreviewMesh)
{
	DestroyStaticPreviewMesh();
	M_StaticPreviewMesh = NewStaticPreviewMesh;
}

void ANomadicVehicle::DestroyStaticPreviewMesh()
{
	if (not IsValid(M_StaticPreviewMesh))
	{
		M_StaticPreviewMesh = nullptr;
		return;
	}

	M_StaticPreviewMesh->SetActorEnableCollision(false);
	M_StaticPreviewMesh->SetActorHiddenInGame(true);
	M_StaticPreviewMesh->Destroy();
	M_StaticPreviewMesh = nullptr;
}

UBuildingExpansionOwnerComp& ANomadicVehicle::GetBuildingExpansionData() const
{
	return *BuildingExpansionComponent;
}

void ANomadicVehicle::OnBuildingExpansionDestroyed(ABuildingExpansion* BuildingExpansion,
                                                   const bool bDestroyedPackedExpansion)
{
	// Updates the array and entries.
	IBuildingExpansionOwner::OnBuildingExpansionDestroyed(BuildingExpansion, bDestroyedPackedExpansion);
	FResourceConversionHelper::OnBxpCreatedOrDestroyed(this);
}

void ANomadicVehicle::OnExpansionResourceConversionChanged()
{
	FResourceConversionHelper::RefreshConversionAbilities(this);
}

void ANomadicVehicle::NoQueue_ExecuteSetResourceConversionEnabled(const bool bEnabled)
{
	FResourceConversionHelper::ManuallySetConvertersEnabled(bEnabled, this);
}

void ANomadicVehicle::NoQueue_ExecuteSetResourceConversionTypeEnabled(const bool bEnabled, const int32 ConversionType)
{
	FResourceConversionHelper::ManuallySetConvertersOfTypeEnabled(bEnabled, ConversionType, this);
}

void ANomadicVehicle::InitializeSovietHeadquarters()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	bool bValidData = false;
	const FNomadicData Data = FRTS_Statics::BP_GetNomadicDataOfPlayer(
		RTSComponent->GetOwningPlayer(), ENomadicSubtype::Nomadic_RusHq, this, bValidData);
	if (not bValidData)
	{
		return;
	}
	RTSComponent->SetUnitSubtype(ENomadicSubtype::Nomadic_RusHq);
	M_ExpansionBuildRadius = Data.ExpansionRadius;
	InitBuildingExpansionOptions(Data.MaxAmountBuildingExpansions, Data.BuildingExpansionOptions);
}

void ANomadicVehicle::InitializePlayerSovietHeadquarters()
{
	using namespace DeveloperSettings::GameBalance::Resources;
	InitializeSovietHeadquarters();
	if (not IsValid(M_ResourceDropOff) && IsValid(BuildingMeshComponent))
	{
		constexpr float TextHeight = 300.f;
		M_ResourceDropOff = NewObject<UResourceDropOff>(this, TEXT("ResourceDropOff"));
		M_ResourceDropOff->RegisterComponent();
		M_ResourceDropOff->InitResourceDropOff(
			{
				{ERTSResourceType::Resource_Radixite, HQBaseRadixiteStorage},
				{ERTSResourceType::Resource_Metal, HQBaseMetalStorage},
				{ERTSResourceType::Resource_VehicleParts, HQBaseVehiclePartsStorage}
			}, BuildingMeshComponent, TEXT("WayPoint"), TextHeight);
		M_ResourceDropOff->SetIsDropOffActive(M_NomadStatus == ENomadStatus::Building);
	}
	if (not IsValid(M_RadiusComp))
	{
		M_RadiusComp = NewObject<UBuildRadiusComp>(this, TEXT("BuildRadius"));
		M_RadiusComp->RegisterComponent();
		M_RadiusComp->SetEnabled(M_NomadStatus == ENomadStatus::Building);
		NomadicBuildRadiusPrivate::RegisterBuildRadiusWithOwner(
			this, M_RadiusComp, FRTSPlayers::GetOwningPlayerOfActor(this), M_BuildRadiusManagerRegisteredWith);
	}
	M_RadiusComp->UpdateRadius(M_ExpansionBuildRadius);
}

FTransform ANomadicVehicle::GetPlannedBuildingTransform() const
{
	if (IsValid(M_StaticPreviewMesh))
	{
		return M_StaticPreviewMesh->GetTransform();
	}
	return M_NomadStatus == ENomadStatus::Building
		       ? GetActorTransform()
		       : FTransform(M_PendingBuildingRotation, M_PendingBuildingLocation);
}

void ANomadicVehicle::SetReplacementBuilding(UStaticMesh& NewBuilding, const FVector& NewUIOffset)
{
	M_BuildingMesh = &NewBuilding;
	M_PreviewMesh = &NewBuilding;
	if (not IsValid(BuildingMeshComponent) || not GetIsValidDeployAnimationComponent())
	{
		return;
	}
	// The Blueprint paints slots of the old building.
	BuildingMeshComponent->EmptyOverrideMaterials();
	M_DeployAnimationComponent->InitDeployAnimation(BuildingMeshComponent, M_DeployMeshComponent, nullptr);
	if (M_NomadStatus == ENomadStatus::Truck)
	{
		M_DesiredTruckUIOffset = NewUIOffset;
		return;
	}
	const bool bIsUnfolding = M_NomadStatus == ENomadStatus::CreatingBuildingMeshAnim;
	if (M_NomadStatus == ENomadStatus::Building || bIsUnfolding)
	{
		// A guest can get to know about the building after it stands.
		BuildingMeshComponent->SetStaticMesh(M_BuildingMesh);
		BuildingMeshComponent->SetVisibility(true);
	}
}

bool ANomadicVehicle::IsBuildingAbleToExpand() const
{
	if (M_NomadStatus == ENomadStatus::Building)
	{
		return true;
	}
	return false;
}

void ANomadicVehicle::UnitDies(const ERTSDeathType DeathType)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not IsUnitAlive() || bM_IsBeingSold)
	{
		// no double calls.
		return;
	}
	GetWorldTimerManager().ClearTimer(M_TruckPhaseTimer);
	M_TruckMontageInstanceId = INDEX_NONE;
	if (GetIsValidDeployAnimationComponent())
	{
		M_DeployAnimationComponent->StopAndHide();
	}
	DestroyStaticPreviewMesh();
	if (IsValid(PlayerController))
	{
		PlayerController->StopNomadicPreviewPlacementForDestroyedVehicle(this);
	}
	DestroyAllBuildingAttachments();
	KillBuildingExpansionsOnDeath();
	if (GetIsValidAircraftOwnerComp())
	{
		M_AircraftOwnerComp->OnAirbaseDies();
	}
	// The planned field defenses and any pit under construction are saved with this vehicle and die with it.
	if (IsValid(M_TrainerComponent))
	{
		M_TrainerComponent->OnOwnerDies();
	}

	// Calls bp event on tank of BP_OnUnitDies(); sets is alive to false.
	Super::UnitDies(DeathType);
}

bool ANomadicVehicle::SellBuilding()
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || bM_IsBeingSold || M_NomadStatus != ENomadStatus::Building)
	{
		return false;
	}
	bM_IsBeingSold = true;
	PlayRandomConstructionSound();
	// Same order as a pack-up, then the parts a death would only clean up at garbage collection.
	SellBuilding_StopBuildingComponents();
	// Before the drop off leaves: an expansion's extra storage is taken off that drop off when the expansion goes.
	SellBuilding_RemoveExpansions();
	if (IsValid(M_ResourceDropOff))
	{
		M_ResourceDropOff->DeregisterForOwnerSale();
	}
	if (IsValid(M_TrainerComponent))
	{
		// After the drop off left: a refund put into this building's storage would leave with it.
		// Refunds what the queued items paid, as cancelling them would, and drops planned field defenses.
		M_TrainerComponent->CancelQueueForOwnerSale();
	}
	DestroyStaticPreviewMesh();
	if (IsValid(PlayerController))
	{
		PlayerController->StopNomadicPreviewPlacementForDestroyedVehicle(this);
	}
	DestroyAllBuildingAttachments();

	// The unit bookkeeping of UnitDies without its effects: no wreck, crew, announcer or BP death event.
	SetUnitDying();
	if (IsValid(RTSComponent))
	{
		RTSComponent->DeregisterFromGameState();
	}
	OnUnitDies.Broadcast();
	// EndPlay deselects it and leaves the selection UI.
	Destroy();
	return true;
}

void ANomadicVehicle::SellBuilding_StopBuildingComponents()
{
	FResourceConversionHelper::OnNomadicExpanded(this, false);
	SetTrainingEnabled(false);
	// Moves garrisoned infantry out before the building goes.
	SetCargoEnabled(false);
	SetReinforcementPointActive(false);
	SetRadiusComponentActive(false);
	SetEnergyComponentActive(false);
	if (GetIsValidAircraftOwnerComp())
	{
		M_AircraftOwnerComp->OnAirbaseDies();
	}
}

void ANomadicVehicle::SellBuilding_RemoveExpansions()
{
	// Copied first: every expansion that goes resets its entry in this owner's expansion array.
	TArray<TWeakObjectPtr<ABuildingExpansion>> LiveExpansions;
	for (const FBuildingExpansionItem& Item : GetBuildingExpansions())
	{
		if (IsValid(Item.Expansion))
		{
			LiveExpansions.Add(Item.Expansion);
		}
	}
	for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : LiveExpansions)
	{
		ABuildingExpansion* Bxp = Expansion.Get();
		if (not IsValid(Bxp))
		{
			continue;
		}
		// EndPlay takes back its storage and bonuses and frees its slot on this owner.
		Bxp->Destroy();
	}
}

void ANomadicVehicle::KillBuildingExpansionsOnDeath()
{
	constexpr float ExpansionKillDamage = 100000000.f;
	// Copied first: every expansion that dies updates this owner's expansion entries.
	TArray<TWeakObjectPtr<ABuildingExpansion>> LiveExpansions;
	for (const FBuildingExpansionItem& Item : GetBuildingExpansions())
	{
		if (IsValid(Item.Expansion) && Item.Expansion->IsUnitAlive())
		{
			LiveExpansions.Add(Item.Expansion);
		}
	}
	for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : LiveExpansions)
	{
		ABuildingExpansion* Bxp = Expansion.Get();
		if (IsValid(Bxp) && Bxp->IsUnitAlive())
		{
			UGameplayStatics::ApplyDamage(Bxp, ExpansionKillDamage, nullptr, this, UDamageType::StaticClass());
		}
	}
}

EAnnouncerVoiceLineType ANomadicVehicle::OverrideAnnouncerDeathVoiceLine(
	const EAnnouncerVoiceLineType OriginalLine) const
{
	if (M_NomadStatus == ENomadStatus::Building)
	{
		return EAnnouncerVoiceLineType::LostNomadicBuilding_StaticBuilding;
	}
	return EAnnouncerVoiceLineType::LostNomadicBuilding_Truck;
}

void ANomadicVehicle::InitNomadicVehicle(
	UStaticMesh* NewPreviewMesh,
	UStaticMesh* NewBuildingMesh,
	UMaterialInstance* NewConstructionAnimationMaterial,
	TArray<UNiagaraSystem*> SmokeSystems,
	const float NewConstructionFrames,
	const float NewConstructionMontageTime,
	const float NewMeshAnimationTime,
	const float NewConvertToVehicleTime,
	const int NewAmountSmokesCovertToVehicle,
	TArray<FBuildingAttachment> NewAttachmentsToSpawn,
	TArray<FBuildingNiagaraAttachment> NewNiagaraAttachmentsToSpawn,
	TArray<FBuildingSoundAttachment> NewSoundAttachmentsToSpawn,
	TArray<FBuildingNavModifierAttachment> NewBuildingNavModifiers,
	const float NewConversionSmokeRadius,
	UTimeProgressBarWidget* NewConversionProgressBar,
	const FVector NewTruckUIOffset,
	const FSelectionDecalSettings NewSelectionDecalSettings,
	const float NewExpansionBuildRadius,
	TArray<USoundCue*> NewConstructionSounds, UStaticMeshComponent* NewBuildingMeshComponent)
{
	if (IsValid(NewPreviewMesh))
	{
		M_PreviewMesh = NewPreviewMesh;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "NewPreviewMesh", "InitNomadicVehicle");
	}

	if (IsValid(NewBuildingMeshComponent))
	{
		BuildingMeshComponent = NewBuildingMeshComponent;
		BuildingMeshComponent->SetVisibility(false);
		BuildingMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (IsValid(RTSComponent))
		{
			FRTS_CollisionSetup::SetupBuildingCollision(BuildingMeshComponent, RTSComponent->GetOwningPlayer());
		}
		else
		{
			RTSFunctionLibrary::ReportError(
				"Failed to initialize building collision settings on nomadic vehicle BuildingMeshComponent because"
				"the RTS component is not valid!"
				"\n Vehicle: " + GetName());
		}
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "NewBuildingMeshComponent", "InitNomadicVehicle");
	}


	if (IsValid(NewBuildingMesh))
	{
		M_BuildingMesh = NewBuildingMesh;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "NewBuildingMesh", "InitNomadicVehicle");
	}
	if (IsValid(NewConstructionAnimationMaterial))
	{
		M_ConstructionAnimationMaterial = NewConstructionAnimationMaterial;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "NewConstructionAnimationMaterial",
		                                                  "InitNomadicVehicle");
	}


	// Never on the class defaults or a template: a deploy mesh saved into the Blueprint became the root of every
	// spawned truck (Ger_HQ_Truck, 2026-11-12), so the chassis physics could no longer move the actor.
	const bool bIsTemplate = HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject);
	if (not bIsTemplate && GetIsValidDeployAnimationComponent() && IsValid(BuildingMeshComponent))
	{
		if (not IsValid(M_DeployMeshComponent))
		{
			// One component per truck for its whole life; hidden and collision-free until a deploy plays.
			M_DeployMeshComponent = NewObject<UStaticMeshComponent>(this, TEXT("DeployAnimationMesh"), RF_Transient);
			M_DeployMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M_DeployMeshComponent->SetCanEverAffectNavigation(false);
			M_DeployMeshComponent->SetVisibility(false);
			M_DeployMeshComponent->SetupAttachment(BuildingMeshComponent);
			M_DeployMeshComponent->RegisterComponent();
		}
		M_DeployAnimationComponent->InitDeployAnimation(BuildingMeshComponent, M_DeployMeshComponent,
		                                                DeployAnimationData);
		M_DeployAnimationComponent->OnPlayConstructionSound.BindUObject(
			this, &ANomadicVehicle::PlayRandomConstructionSound);
	}
	if (NewConstructionFrames <= 0.f)
	{
		M_ConstructionFrames = 30.f;
	}
	else
	{
		M_ConstructionFrames = NewConstructionFrames;
	}
	if (NewConstructionMontageTime <= 0.f)
	{
		M_ConstructionMontageTime = 20.f;
	}
	else
	{
		M_ConstructionMontageTime = NewConstructionMontageTime;
	}
	if (NewMeshAnimationTime <= 0.f)
	{
		M_MeshAnimationTime = 30.f;
	}
	else
	{
		M_MeshAnimationTime = NewMeshAnimationTime;
	}
	if (NewConvertToVehicleTime <= 0.f)
	{
		M_ConvertToVehicleTime = 20.f;
	}
	else
	{
		M_ConvertToVehicleTime = NewConvertToVehicleTime;
	}
	M_AttachmentsToSpawn = NewAttachmentsToSpawn;
	M_NiagaraAttachmentsToSpawn = NewNiagaraAttachmentsToSpawn;
	M_SoundAttachmentsToSpawn = NewSoundAttachmentsToSpawn;
	M_ConversionProgressBar = NewConversionProgressBar;
	M_DesiredTruckUIOffset = NewTruckUIOffset;
	M_SelectionDecalSettings = NewSelectionDecalSettings;
	M_ExpansionBuildRadius = NewExpansionBuildRadius;
	M_NavModifierAttachmentsToSpawn = NewBuildingNavModifiers;
	for (auto EachNewConstructionSound : NewConstructionSounds)
	{
		if (IsValid(EachNewConstructionSound))
		{
			M_ConstructionSounds.Add(EachNewConstructionSound);
		}
	}
}

UStaticMeshComponent* ANomadicVehicle::AddStaticMeshCompToBuildingMesh(const FName SocketName, UStaticMesh* Mesh)
{
	if(not IsValid(BuildingMeshComponent) || not BuildingMeshComponent->DoesSocketExist(SocketName))
	{
		const FString BuildingMeshName  = IsValid(BuildingMeshComponent) && IsValid(BuildingMeshComponent->GetStaticMesh()) ? BuildingMeshComponent->GetStaticMesh()->GetName() : "Invalid";
		RTSFunctionLibrary::ReportError("Cannot add static mesh component to building mesh because the socket does not exist!"
			"\n Socket Name: " + SocketName.ToString() +
			"\n Building Mesh: " + BuildingMeshName +
			"\n Vehicle: " + GetName());
		return nullptr;
	}
	UStaticMeshComponent* NewComp = NewObject<UStaticMeshComponent>(this);
	if(not IsValid(NewComp))
	{
		RTSFunctionLibrary::ReportError("Failed to create new static mesh component in ANomadicVehicle::AddStaticMeshCompToBuildingMesh");
		return nullptr;
	}
	NewComp->SetStaticMesh(Mesh);
	NewComp->Activate();
	NewComp->RegisterComponent();
	NewComp->AttachToComponent(BuildingMeshComponent, FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketName);
	return NewComp;
}

void ANomadicVehicle::BeginPlay()
{
	Super::BeginPlay();
	if (IsValid(M_RadiusComp))
	{
		// The radius is build zone for the owner of this truck only; an owner without player state (AI, neutral)
		// has no build radius manager and registers nowhere.
		const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(this);
		NomadicBuildRadiusPrivate::RegisterBuildRadiusWithOwner(
			this, M_RadiusComp, OwningPlayer, M_BuildRadiusManagerRegisteredWith);
		if (not M_BuildRadiusManagerRegisteredWith.IsValid() and FRTSPlayerStates::HasPlayerState(this, OwningPlayer)
			&& (not FRTSPlayers::HasMatchRoles() || not FRTSNetRole::GetIsConnectedClient(*this)
				|| FRTSPlayerStates::GetControllerOfPlayer(this, OwningPlayer)))
		{
			RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "PlayerBuildRadiusManager",
			                                                      "ANomadicVehicle::BeginPlay", this);
		}
		if (IsValid(RTSComponent))
		{
			// A truck that changes hands leaves the build zone of its old owner and joins that of its new one.
			RTSComponent->OnOwningPlayerChanged.AddWeakLambda(
				this, [this](const uint8 /*OldOwningPlayer*/, const uint8 NewOwningPlayer)
				{
					if (not IsValid(M_RadiusComp))
					{
						return;
					}
					NomadicBuildRadiusPrivate::RegisterBuildRadiusWithOwner(
						this, M_RadiusComp, NewOwningPlayer, M_BuildRadiusManagerRegisteredWith);
				});
		}
	}
	if (bStartAsConvertedToBuilding)
	{
		StartAsConvertedBuilding();
	}
	// Hide the cargo UI before it is setup (cargo UI is setup after we convert to building)
	// Also without a cargo component: the HQs hold no squads, but their health bar Blueprint has the seat text and
	// squad slots, which would otherwise stay visible as designed.
	HideCargoUI();
	CheckForUpgrades();
}

void ANomadicVehicle::CheckForUpgrades()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}

	RTSComponent->OnNomadicInitializedLookingForUpgrades(this);
}

void ANomadicVehicle::BeginDestroy()
{
	if (IsValid(M_RadiusComp))
	{
		// Only the manager that holds the radius is asked to drop it.
		if (UPlayerBuildRadiusManager* PlayerBuildRadiusManager = M_BuildRadiusManagerRegisteredWith.Get())
		{
			PlayerBuildRadiusManager->UnregisterBuildRadiusComponent(M_RadiusComp);
		}
	}
	M_BuildRadiusManagerRegisteredWith.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TruckPhaseTimer);
	}
	DestroyStaticPreviewMesh();
	if (IsValid(PlayerController))
	{
		PlayerController->StopNomadicPreviewPlacementForDestroyedVehicle(this);
	}
	DestroyAllBuildingAttachments();
	Super::BeginDestroy();
}

void ANomadicVehicle::PostInitializeComponents()
{
	// Inits components
	Super::PostInitializeComponents();
	// find if we have a UBuildRadiusComp component.
	if (UBuildRadiusComp* RadiusComp = FindComponentByClass<UBuildRadiusComp>())
	{
		M_RadiusComp = RadiusComp;
	}
	if (UCargo* CargoComp = FindComponentByClass<UCargo>())
	{
		M_CargoComp = CargoComp;
	}
	if (UEnergyComp* EnergyComp = FindComponentByClass<UEnergyComp>())
	{
		M_EnergyComp = EnergyComp;
	}
	if (UResourceDropOff* ResourceDropOff = FindComponentByClass<UResourceDropOff>())
	{
		M_ResourceDropOff = ResourceDropOff;
		// Start inactive as a truck cannot have resources being dropped off.
		M_ResourceDropOff->SetIsDropOffActive(false);
	}
	// Discover optional AircraftOwner component on this vehicle BP
	if (UAircraftOwnerComp* Found = FindComponentByClass<UAircraftOwnerComp>())
	{
		M_AircraftOwnerComp = Found;
	}
	if (UTrainerComponent* TrainerComp = FindComponentByClass<UTrainerComponent>())
	{
		M_TrainerComponent = TrainerComp;
	}
	if(UReinforcementPoint* ReinforcementPointComp = FindComponentByClass<UReinforcementPoint>())
	{
		M_ReinforcementPoint = ReinforcementPointComp;
	}
	M_WallHoleDamage = FindComponentByClass<UWallHoleDamageComponent>();
}

float ANomadicVehicle::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                                  AController* EventInstigator, AActor* DamageCauser)
{
	const bool bFeedsWallHoles = IsValid(M_WallHoleDamage) && IsValid(HealthComponent) && IsUnitAlive()
		&& M_NomadStatus == ENomadStatus::Building && not FRTSNetRole::GetIsConnectedClient(*this);
	if (not bFeedsWallHoles)
	{
		return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	}
	// A killing hit dies inside Super, so the collapse has to know the shot direction before it.
	M_WallHoleDamage->NoteIncomingShot(DamageEvent, DamageCauser);
	const float HealthBefore = HealthComponent->GetCurrentHealth();
	const float Result = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (not IsUnitAlive() || not IsValid(M_WallHoleDamage) || not IsValid(HealthComponent))
	{
		return Result;
	}
	const float HealthAfter = HealthComponent->GetCurrentHealth();
	M_WallHoleDamage->SetOwnerMaxHealth(HealthComponent->GetMaxHealth());
	M_WallHoleDamage->OnOwnerDamaged(HealthBefore - HealthAfter, DamageEvent, DamageCauser, HealthBefore, HealthAfter);
	return Result;
}

void ANomadicVehicle::SetupMountCollision(UMeshComponent* MountMesh)
{
	// Without an RTS component the mount is set up as that of the first AI player, as it always was.
	int32 OwningPlayer = FRTSPlayers::EnemySeat();
	if (GetIsValidRTSComponent())
	{
		OwningPlayer = RTSComponent->GetOwningPlayer();
	}
	if (EnsureRTSOverlapEvasionComponent())
	{
		RTSOverlapEvasionComponent->TrackOverlapMeshOfOwner(this, MountMesh);
	}
	FRTS_CollisionSetup::SetupNomadicMountCollision(MountMesh, OwningPlayer);
}

void ANomadicVehicle::ExecuteMoveCommand(const FVector MoveToLocation)
{
	if (M_NomadStatus == ENomadStatus::Truck)
	{
		// Executes move command in bp and sets gears in ChaosVehicle.
		// Sets turrets to autoEngage enemies in TankMaster.
		Super::ExecuteMoveCommand(MoveToLocation);
	}
	else
	{
		// todo warning unit not able to move.
		DoneExecutingCommand(EAbilityID::IdMove);
	}
}

void ANomadicVehicle::OnUnitIdleAndNoNewCommands()
{
	// Manual broadcast instead of using super call as tank master does the rotation logic differently and calling super
	// would result in conflicting rotation logic.
	OnUnitIdleAndNoNewCommandsDelegate.Broadcast();
	if (not GetIsSpawning())
	{
		if (M_NomadStatus == ENomadStatus::Truck)
		{
			// Only affect navmesh if we are a truck.
			if (IsValid(RTSNavCollision))
			{
				RTSNavCollision->EnableAffectNavmesh(true);
			}
			else
			{
				RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "RTSNavCollision",
				                                                      "ANomadicVehicle::OnUnitIdleAndNoNewCommands",
				                                                      this);
			}
		}
	}
	// do the tank master logic by hand as we do not want to call super due to the nomad status related logic.
	const bool bAlwaysFinalRotate = GetForceFinalRotationRegardlessOfReverse();
	const bool bUseFinalRotation = (not bWasLastMovementReverse || bAlwaysFinalRotate);
	if (bUseFinalRotation && M_NomadStatus == ENomadStatus::Truck)
	{
		// We finished our chain of commands and ended in a non-reverse movement; rotate towards the movement direction.
		RotateTowardsFinalMovementRotation();
		return;
	}
	// In this case we have finished the chain of commands with possibly a movement command at the end, however,
	// this command ended in a reverse movement and thus we do not want the vehicle to rotate; reset.
	ResetRotateTowardsFinalMovementRotation();
}

void ANomadicVehicle::TerminateMoveCommand()
{
	Super::TerminateMoveCommand();
}


void ANomadicVehicle::ExecuteCreateBuildingCommand(const FVector BuildingLocation, const FRotator BuildingRotation)
{
	// A client starts no deployment: the building state and the times of each step come from the host.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (GetIsValidRTSNavCollision())
	{
		RTSNavCollision->EnableAffectNavmesh(false);
	}

	M_PendingBuildingLocation = BuildingLocation;
	M_PendingBuildingRotation = BuildingRotation;
	M_BuildingMoveFailureCount = 0;
	bM_IsMovingToBuildingLocation = true;
	MoveToBuildingLocationForConstruction();
}

EAlliedVehiclePassage ANomadicVehicle::GetAlliedVehiclePassage() const
{
	if (bM_IsMovingToBuildingLocation && M_NomadStatus == ENomadStatus::Truck)
	{
		return EAlliedVehiclePassage::PushAside;
	}
	return Super::GetAlliedVehiclePassage();
}

bool ANomadicVehicle::GetCanBePushedAside() const
{
	return GetIsInTruckMode() && not bM_IsMovingToBuildingLocation && Super::GetCanBePushedAside();
}

float ANomadicVehicle::GetAlliedPushGoalClearRadius() const
{
	if (not bM_IsMovingToBuildingLocation)
	{
		return 0.f;
	}
	// The placed preview has the footprint and rotation the building gets; without one the mesh bounds stand in.
	if (IsValid(M_StaticPreviewMesh))
	{
		constexpr bool bIncludeNonCollidingComponents = true;
		const FBox PreviewBounds = M_StaticPreviewMesh->GetComponentsBoundingBox(bIncludeNonCollidingComponents);
		if (PreviewBounds.IsValid)
		{
			return FVector2D(PreviewBounds.GetExtent()).Size();
		}
	}
	const UStaticMesh* FootprintMesh = IsValid(M_PreviewMesh) ? M_PreviewMesh : M_BuildingMesh;
	if (not IsValid(FootprintMesh))
	{
		return 0.f;
	}
	return FVector2D(FootprintMesh->GetBounds().BoxExtent).Size();
}

UEnergyComp* ANomadicVehicle::GetEnergyComp() const
{
	return M_EnergyComp;
}

float ANomadicVehicle::GetBuildingRadius() const
{
	if (IsValid(M_RadiusComp))
	{
		return M_RadiusComp->GetRadius();
	}
	return 0.f;
}

// Step 1
void ANomadicVehicle::StartBuildingConstruction()
{
	if (not GetIsValidAINomadicVehicle() || not IsValid(ChassisMesh))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(
			this,
			"AINomadicVehicle or ChassisMesh",
			"ANomadicVehicle::StartBuildingConstruction");
		return;
	}

	OnNomadConvertToBuilding.Broadcast();
	M_NomadStatus = ENomadStatus::CreatingBuildingRotating;
	// Save the preview transform.
	M_BuildingTransform = IsValid(M_StaticPreviewMesh)
		? M_StaticPreviewMesh->GetTransform()
		: FTransform(M_PendingBuildingRotation, M_PendingBuildingLocation);
	// Destroy after start mesh animation as we need the preview mesh to block other buildings.
	if (IsValid(M_StaticPreviewMesh))
	{
		// Units cleared when the building was placed may have driven back onto it since. Only units of this
		// truck's owner are ordered away.
		FMoveUnitsFromConstruction::MoveOverlappingUnitsOfPlayerAwayFromConstruction(
			this,
			M_StaticPreviewMesh,
			M_BuildingTransform.Rotator(),
			FRTSPlayers::GetOwningPlayerOfActor(this),
			this);
		M_StaticPreviewMesh->SetActorHiddenInGame(true);
	}
	StartBuildingConstruction_ClearAIFootprint();
	AINomadicVehicle->StopBehaviourTree();
	// teleport to the building location.
	FHitResult HitResult;
	ChassisMesh->SetWorldLocation(M_BuildingTransform.GetLocation(), false, &HitResult,
	                              ETeleportType::TeleportPhysics);
	// Standalone rotation without command queue.
	ExecuteRotateTowardsCommand(M_BuildingTransform.Rotator(), false);
}

void ANomadicVehicle::StartBuildingConstruction_ClearAIFootprint() const
{
	// The player's placement refuses blocked ground; the AI's site planner does not look at trees, doodads or
	// capturable objects, so the spot is cleared for it.
	const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(this);
	if (not FRTSPlayers::IsValidPlayer(OwningPlayer) || not FRTSPlayers::IsAIPlayer(OwningPlayer)
		|| not IsValid(M_BuildingMesh) || not IsValid(BuildingMeshComponent))
	{
		return;
	}
	// The building mesh keeps its offset and scale on the truck, which is teleported to the site; its world rotation
	// is set to the building rotation (FinishTruckPhase).
	const FTransform ActorAtSite(M_BuildingTransform.GetRotation(), M_BuildingTransform.GetLocation(), GetActorScale3D());
	const FTransform MeshAtSite(M_BuildingTransform.GetRotation(),
		ActorAtSite.TransformPosition(BuildingMeshComponent->GetRelativeLocation()),
		BuildingMeshComponent->GetRelativeScale3D() * GetActorScale3D());
	const FBoxSphereBounds MeshBounds = M_BuildingMesh->GetBounds();
	const FVector Scale = MeshAtSite.GetScale3D().GetAbs();
	const FVector2D HalfExtent(MeshBounds.BoxExtent.X * Scale.X, MeshBounds.BoxExtent.Y * Scale.Y);
	const FVector2D Center(MeshBounds.Origin.X * Scale.X, MeshBounds.Origin.Y * Scale.Y);
	const TArray<const AActor*> ActorsToKeep = {this, M_StaticPreviewMesh.Get()};
	FConstructionFootprintClearer::ClearFootprint(GetWorld(), MeshAtSite, HalfExtent, Center, ActorsToKeep);
}

float ANomadicVehicle::GetBxpExpansionRange() const
{
	return M_ExpansionBuildRadius;
}

FVector ANomadicVehicle::GetBxpOwnerLocation() const
{
	return GetActorLocation();
}

// Step 2
void ANomadicVehicle::OnFinishedStandaloneRotation()
{
	if (IsValid(M_ConversionProgressBar))
	{
		RTSFunctionLibrary::PrintString("Finished standalone rotation");
		M_NomadStatus = ENomadStatus::CreatingBuildingTruckAnim;
		M_ConversionProgressBar->StartProgressBar(GetTotalConstructionTime());

		// Prevents any further commands from being executed called with true.
		// See OnBuildingFinished.
		SetCommandQueueEnabled(false);
		// OutFOVFar can stop the chassis tick for the entire montage.
		GetWorldTimerManager().SetTimer(M_TruckPhaseTimer, this, &ANomadicVehicle::FinishTruckPhase,
		                                M_ConstructionMontageTime, false);
		const int32 PreviousMontageId = GetActiveChassisMontageId();
		BeginBuildingTruckAnimationMontage();
		const int32 StartedMontageId = GetActiveChassisMontageId();
		M_TruckMontageInstanceId = StartedMontageId != PreviousMontageId ? StartedMontageId : INDEX_NONE;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorComponent(
			this,
			"M_ConversionProgressBar",
			"ANomadicVehicle::OnFinishedStandaloneRotation");
	}
}


int32 ANomadicVehicle::GetActiveChassisMontageId() const
{
	const UAnimInstance* Anim = IsValid(ChassisMesh) ? ChassisMesh->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* Montage = IsValid(Anim) ? Anim->GetActiveMontageInstance() : nullptr;
	return Montage ? Montage->GetInstanceID() : INDEX_NONE;
}

void ANomadicVehicle::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (M_NomadStatus == ENomadStatus::CreatingBuildingTruckAnim && M_TruckMontageInstanceId != INDEX_NONE)
	{
		SyncTruckMontage();
	}
}

void ANomadicVehicle::SyncTruckMontage() const
{
	if (not IsValid(ChassisMesh) || not ChassisMesh->IsComponentTickEnabled() || ChassisMesh->bPauseAnims)
	{
		return;
	}
	UAnimInstance* Anim = ChassisMesh->GetAnimInstance();
	FAnimMontageInstance* Montage = IsValid(Anim) ? Anim->GetMontageInstanceForID(M_TruckMontageInstanceId) : nullptr;
	if (not Montage || not Montage->IsActive())
	{
		return;
	}
	// Seek only after a visible lag, leaving normal montage playback and blending alone.
	constexpr float CatchUpThresholdSeconds = 0.1f;
	const float Elapsed = GetWorldTimerManager().GetTimerElapsed(M_TruckPhaseTimer);
	const float Target = Elapsed * GetConstructionTimeInPlayRate();
	if (Target > Montage->GetPosition() + CatchUpThresholdSeconds)
	{
		Montage->SetPosition(FMath::Min(Target, Montage->Montage->GetPlayLength()));
	}
}

void ANomadicVehicle::OnTruckMontageFinished()
{
	// Compatibility with existing graphs. Even a late completion from a cancelled run must be harmless.
}

void ANomadicVehicle::CancelTruckPhase()
{
	GetWorldTimerManager().ClearTimer(M_TruckPhaseTimer);
	M_TruckMontageInstanceId = INDEX_NONE;
	M_NomadStatus = ENomadStatus::Truck;
	BPStopTruckAnimationMontage();
	RTSFunctionLibrary::PrintString("terminate building command as MONTAGE");
}

// Step 3
void ANomadicVehicle::FinishTruckPhase()
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || M_NomadStatus != ENomadStatus::CreatingBuildingTruckAnim)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(M_TruckPhaseTimer);
	M_TruckMontageInstanceId = INDEX_NONE;
	const UWorld* World = GetWorld();
	if (World && IsValid(BuildingMeshComponent))
	{
		// Hide the vehicle mesh
		SetDisableChaosVehicleMesh(true);
		M_NomadStatus = ENomadStatus::CreatingBuildingMeshAnim;
		// Retire a frozen montage before the chassis is shown again on pack-up.
		BPStopTruckAnimationMontage();

		// Set transform of the building mesh to the transform of the preview mesh.
		// BuildingMeshComponent->SetWorldTransform(m_BuildingTransform);
		BuildingMeshComponent->SetWorldRotation(M_BuildingTransform.Rotator());

		// Cleanup preview mesh as now the collision of the building mesh will take over.
		DestroyStaticPreviewMesh();

		// The building mesh collides from now on; it stays hidden while the deploy mesh animates (unless the
		// building has no baked deploy, then it simply stands there for the mesh animation time).
		BuildingMeshComponent->SetStaticMesh(M_BuildingMesh);
		BuildingMeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		// Vehicles path around the solid mesh from now on, through the deploy animation too.
		FNomadicVehicleNavFootprint::SetFootprintEnabled(*this, true);

		// Offset the truck UI.
		MoveTruckUIWithLocalOffsets(true);

		// Set decal to buildig mode
		AdjustSelectionDecalToConversion(true);

		if (GetIsValidDeployAnimationComponent())
		{
			BuildingMeshComponent->SetVisibility(not M_DeployAnimationComponent->GetHasDeployAnimation());
			M_DeployAnimationComponent->PlayDeploy(
				M_MeshAnimationTime,
				FOnNomadicDeployAnimationFinished::CreateUObject(this, &ANomadicVehicle::OnDeployAnimationFinished));
		}
		else
		{
			BuildingMeshComponent->SetVisibility(true);
			OnDeployAnimationFinished();
		}
		BPOnStartMeshAnimation();
	}
}

// Step 4
void ANomadicVehicle::OnFinishedConvertingToBuilding()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	AnnounceConversion();
	FResourceConversionHelper::OnNomadicExpanded(this, true);
	// Rebuilt on the final mesh and sockets (a building that starts converted never played the mesh animation);
	// before the packed expansions come back, which keep this building's lanes open.
	FNomadicVehicleNavFootprint::SetFootprintEnabled(*this, true);
	OnConvertToBuilding_PlacePackedBxps();
	OnFinishedConvertToBuilding_HandleInstanceSpecificComponents();

	CreateBuildingAttachments();
	// Set max health to building health.
	AdjustMaxHealthForConversion(false);
	// Restore any resource visualisation of resources stored in the DropOff Component.
	RestoreResourceStorageVisualisation();
	// Initialize airbase if present.
	OnFinishedConvertToBuilding_UnpackAirbase();
	if (IsValid(M_ConversionProgressBar) && IsValid(PlayerController))
	{
		M_NomadStatus = ENomadStatus::Building;
		// Re-placed expansions may have reported their converters before the status reached Building.
		FResourceConversionHelper::RefreshConversionAbilities(this);
		// Stop before the training component uses the same progress bar.
		M_ConversionProgressBar->StopProgressBar();
		PlayerController->TruckConverted(this, true);
	}
	else
	{
		RTSFunctionLibrary::ReportError("M_ConversionProgressBar or PlayerController is null!"
			"\n In function: ANomadicVehicle::OnBuildingFinished"
			"For nomadic vehicle: " + GetName());
	}
	// IMPORTANT: set after status change to building!!
	// Open command queue by calling cancel.
	SetCommandQueueEnabled(true);
	RemoveMoveAbilityAfterFinishedConvertingToBuilding();
	OnNomadFinishedConvertToBuilding.Broadcast();
	// Propagate to blueprints.
	BP_OnFinishedConvertingToBuilding();
}

void ANomadicVehicle::OnFinishedConvertToBuilding_HandleInstanceSpecificComponents()
{
	// This evaluating to false is not an error as not all nomadic vehicles have a build radius component.
	SetRadiusComponentActive(true);
	SetReinforcementPointActive(true);
	SetEnergyComponentActive(true);
	// Allow Resources to be dropped off now.
	SetResourceDropOffActive(true);
	// If we have a trainer comp, set the training to be enabled.
	// This component will now use the progress bar.
	SetTrainingEnabled(true);
	SetCargoEnabled(true);
}

void ANomadicVehicle::RemoveMoveAbilityAfterFinishedConvertingToBuilding()
{
	bM_HasCachedMoveAbilityIndex = false;
	M_CachedMoveAbilityIndex = INDEX_NONE;
	bM_HasCachedReverseMoveAbilityIndex = false;
	M_CachedReverseMoveAbilityIndex = INDEX_NONE;

	UCommandData* CommandData = GetIsValidCommandData();
	if (not IsValid(CommandData))
	{
		return;
	}

	const TArray<FUnitAbilityEntry> CurrentAbilities = CommandData->GetAbilities();
	const int32 MoveAbilityIndex = CurrentAbilities.IndexOfByPredicate([](const FUnitAbilityEntry& AbilityEntry)
	{
		return AbilityEntry.AbilityId == EAbilityID::IdMove;
	});
	const int32 ReverseMoveAbilityIndex = CurrentAbilities.IndexOfByPredicate([](const FUnitAbilityEntry& AbilityEntry)
	{
		return AbilityEntry.AbilityId == EAbilityID::IdReverseMove;
	});
	if (MoveAbilityIndex == INDEX_NONE && ReverseMoveAbilityIndex == INDEX_NONE)
	{
		return;
	}

	if (MoveAbilityIndex != INDEX_NONE)
	{
		M_CachedMoveAbilityIndex = MoveAbilityIndex;
		bM_HasCachedMoveAbilityIndex = true;
		if (not RemoveAbility(EAbilityID::IdMove))
		{
			RTSFunctionLibrary::ReportError("Failed to remove move ability for nomadic vehicle in building mode."
				"\n At function: ANomadicVehicle::RemoveMoveAbilityAfterFinishedConvertingToBuilding"
				"\n For nomadic vehicle: " + GetName());
			bM_HasCachedMoveAbilityIndex = false;
			M_CachedMoveAbilityIndex = INDEX_NONE;
		}
	}

	if (ReverseMoveAbilityIndex != INDEX_NONE)
	{
		M_CachedReverseMoveAbilityIndex = ReverseMoveAbilityIndex;
		bM_HasCachedReverseMoveAbilityIndex = true;
		if (not RemoveAbility(EAbilityID::IdReverseMove))
		{
			RTSFunctionLibrary::ReportError("Failed to remove reverse move ability for nomadic vehicle in building mode."
				"\n At function: ANomadicVehicle::RemoveMoveAbilityAfterFinishedConvertingToBuilding"
				"\n For nomadic vehicle: " + GetName());
			bM_HasCachedReverseMoveAbilityIndex = false;
			M_CachedReverseMoveAbilityIndex = INDEX_NONE;
		}
	}
}

void ANomadicVehicle::OnFinishedConvertToBuilding_UnpackAirbase()
{
	if (GetIsValidAircraftOwnerComp() && IsValid(BuildingMeshComponent) && GetIsValidRTSComponent())
	{
		bool bValidData = false;
		const FNomadicData NomadicData = FRTS_Statics::BP_GetNomadicDataOfPlayer(
			RTSComponent->GetOwningPlayer(), RTSComponent->GetSubtypeAsNomadicSubtype(), this, bValidData);
		if (not bValidData)
		{
			RTSFunctionLibrary::ReportWarning(
				"FAILED to get valid nomadic data in ANomadicVehicle::OnFinishedConvertingToBuilding");
		}
		M_AircraftOwnerComp->UnpackAirbase(BuildingMeshComponent, NomadicData.RepairPowerMlt);
	}
}


void ANomadicVehicle::TerminateCreateBuildingCommand()
{
	Super::TerminateCreateBuildingCommand();
	bM_IsMovingToBuildingLocation = false;
	if (IsValid(PlayerController) && IsValid(M_ConversionProgressBar) && GetIsValidAINomadicVehicle())
	{
		M_ConversionProgressBar->StopProgressBar();
		CancelPendingTrackedMove();
		AINomadicVehicle->ClearMovementRequestOwnership();
		AINomadicVehicle->StopMovement();
		// The static preview remains hidden but collision-enabled while the truck is rotating or playing
		// its montage, so every create-building cancellation must remove it before returning to truck mode.
		DestroyStaticPreviewMesh();
		switch (M_NomadStatus)
		{
		case ENomadStatus::Truck:
			RTSFunctionLibrary::PrintString("terminate building command as truck");
			AINomadicVehicle->StopBehaviourTree();
			break;
		case ENomadStatus::CreatingBuildingRotating:
			StopRotating();
			RTSFunctionLibrary::PrintString("terminate building command as ROTATING creating building");
			M_NomadStatus = ENomadStatus::Truck;
			break;
		case ENomadStatus::CreatingBuildingTruckAnim:
			CancelTruckPhase();
			break;
		case ENomadStatus::CreatingBuildingMeshAnim:
			RTSFunctionLibrary::PrintString("terminate building command as MESH ANIMATION");
			CancelBuildingMeshAnimation();
		// Set decal to truck mode
			AdjustSelectionDecalToConversion(false);
			M_NomadStatus = ENomadStatus::Truck;
			break;
		case ENomadStatus::Building:
			break;
		default:
			RTSFunctionLibrary::PrintString("cancel building command but is not building!");
		}

		// Only show conversion to construct building if the vehicle did cancel the building command
		// NOT if the vehicle ended the construction command and is now a building.
		if (PlayerController && PlayerController->GetMainMenuUI() && M_NomadStatus == ENomadStatus::Truck)
		{
			// Only show the construct building button if this unit is the primary selected unit.
			PlayerController->GetMainMenuUI()->RequestShowConstructBuilding(this);
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError("M_ConversionProgressBar, PlayerController or AINomadicVehicle is null!"
			"\n In function: ANomadicVehicle::TerminateCreateBuildingCommand"
			"For nomadic vehicle: " + GetName());
	}
}

void ANomadicVehicle::ExecuteConvertToVehicleCommand()
{
	// A client starts no pack-up: the building state and the times of each step come from the host.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	// The track of its rail base starts in the hall.
	if (UShieldRailPlayerHQComponent::GetIsRooted(this))
	{
		return;
	}
	if (not IsValid(M_ConversionProgressBar) || not IsValid(PlayerController))
	{
		RTSFunctionLibrary::ReportError("M_ConversionProgressBar or PlayerController is null!"
			"\n In function: ANomadicVehicle::ExecuteConvertToVehicleCommand"
			"For nomadic vehicle: " + GetName());
		return;
	}
	M_NomadStatus = ENomadStatus::CreatingTruck;
	if (IsValid(M_WallHoleDamage))
	{
		M_WallHoleDamage->ClearAllDamage();
	}
	FResourceConversionHelper::OnNomadicExpanded(this, false);
	OnStartConvertToVehicle_HandleInstanceSpecificComponents();

	OnNomadConvertToVehicle.Broadcast();

	// Starts animations for packing up expansions.
	StartPackUpAllExpansions(M_ConvertToVehicleTime);

	// Prevents any further commands from being added to the queue until called with true.
	// See finished converting to vehicle.
	SetCommandQueueEnabled(false);


	if (UseTrainingPreview())
	{
		M_TrainingPreviewHelper.HandleTrainingDisabledOrNomadTruck();
	}

	ScheduleAttachmentRemovalForPackUp();

	// After training component stopped using it.
	M_ConversionProgressBar->StartProgressBar(M_ConvertToVehicleTime);

	// The baked deploy plays backwards into the truck; the building mesh keeps its collision until the truck is back.
	if (GetIsValidDeployAnimationComponent() && IsValid(BuildingMeshComponent))
	{
		BuildingMeshComponent->SetVisibility(not M_DeployAnimationComponent->GetHasDeployAnimation());
		M_DeployAnimationComponent->PlayPackUp(
			M_ConvertToVehicleTime,
			FOnNomadicDeployAnimationFinished::CreateUObject(this, &ANomadicVehicle::OnPackUpAnimationFinished));
	}
	if (PlayerController->GetMainMenuUI())
	{
		PlayerController->GetMainMenuUI()->RequestShowCancelVehicleConversion(this);
	}
	// Propagate to blueprints.
	BP_OnStartedConvertingToVehicle();
}

void ANomadicVehicle::TerminateConvertToVehicleCommand()
{
	if (not IsValid(PlayerController) || not IsValid(M_ConversionProgressBar))
	{
		RTSFunctionLibrary::ReportError("M_ConversionProgressBar or PlayerController is null!"
			"\n In function: ANomadicVehicle::TerminateConvertToVehicleCommand"
			"For nomadic vehicle: " + GetName());
	}
	if (M_NomadStatus != ENomadStatus::CreatingTruck)
	{
		return;
	}
	OnCancelledConvertToVehicle_HandleInstanceSpecificComponents();

	if (GetIsValidAircraftOwnerComp())
	{
		M_AircraftOwnerComp->OnPackUpAirbaseCancelled();
	}

	M_NomadStatus = ENomadStatus::Building;
	M_ConversionProgressBar->StopProgressBar();
	if (GetIsValidDeployAnimationComponent())
	{
		M_DeployAnimationComponent->StopAndHide();
	}
	if (IsValid(BuildingMeshComponent))
	{
		BuildingMeshComponent->SetVisibility(true);
	}

	if (PlayerController->GetMainMenuUI())
	{
		// Only show the convert to vehicle button if this unit is the primary selected unit.
		PlayerController->GetMainMenuUI()->RequestShowConvertToVehicle(this);
	}
	// Propagate to possible bxps to cancel the packing.
	CancelPackUpExpansions();
	FResourceConversionHelper::OnNomadicExpanded(this, true);
	// Create the building attachments again, unless the cancel came before their delayed removal.
	if (not CancelPendingAttachmentRemoval())
	{
		CreateBuildingAttachments();
	}

	SetCommandQueueEnabled(true);
	OnNomadCancelledConvertToVehicle.Broadcast();
	// Propagate to Blueprints.
	BP_OnCancelledConvertingToVehicle();
}

void ANomadicVehicle::MoveTruckUIWithLocalOffsets(const bool bMoveToBuildingPosition)
{
	if (IsValid(M_ConversionProgressBar) && IsValid(HealthComponent))
	{
		if (M_DesiredTruckUIOffset.Equals(FVector::ZeroVector))
		{
			return;
		}
		if (bMoveToBuildingPosition)
		{
			// Calculate the offset to apply to the UI components based on the building mesh
			const FVector DesiredLocation = BuildingMeshComponent->GetRelativeLocation() + M_DesiredTruckUIOffset;
			// Save components original locations
			M_TruckUIElementLocations.Key = HealthComponent->GetLocalLocation();
			M_TruckUIElementLocations.Value = M_ConversionProgressBar->GetLocalLocation();
			const float ZDifference = M_TruckUIElementLocations.Key.Z - M_TruckUIElementLocations.Value.Z;
			HealthComponent->SetLocalLocation(DesiredLocation);
			M_ConversionProgressBar->SetLocalLocation(DesiredLocation + FVector(0.f, 0.f, ZDifference));
		}
		else
		{
			HealthComponent->SetLocalLocation(M_TruckUIElementLocations.Key);
			M_ConversionProgressBar->SetLocalLocation(M_TruckUIElementLocations.Value);
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError("M_ConversionProgressBar or HealthComponent is null!"
			"\n In function: ANomadicVehicle::MoveTruckUIWithLocalOffsets"
			"For nomadic vehicle: " + GetName());
	}
}

void ANomadicVehicle::OnConvertToBuilding_PlacePackedBxps()
{
	TScriptInterface<IBuildingExpansionOwner> BxpOwnerSmartPointer = this;
	if (not BxpOwnerSmartPointer || not GetIsValidPlayerControler())
	{
		return;
	}
	// Uses the async spawner to batch load all of the building expansions that are packed and attached.
	BxpOwnerSmartPointer->BatchAsyncLoadAttachedPackedBxps(
		PlayerController,
		BxpOwnerSmartPointer);
}

void ANomadicVehicle::HideCargoUI()
{
	if (not GetIsValidHealthComponent())
	{
		return;
	}
	TWeakObjectPtr<ANomadicVehicle> WeakThis(this);
	auto OnHealthUILoaded = [WeakThis](UHealthComponent* HealthComp)
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		UWidgetComponent* WidgetComp = HealthComp->GetHealthBarWidgetComp();
		if (not IsValid(WidgetComp))
		{
			RTSFunctionLibrary::ReportErrorVariableNotInitialised(WeakThis.Get(),
			                                                      "HealthComponent->GetHealthBarWidgetComp()",
			                                                      "ANomadicVehicle::HideCargoUI", WeakThis.Get());
			return;
		}
		if (UUserWidget* UserWidget = WidgetComp->GetUserWidgetObject())
		{
			if (UW_GarrisonHealthBar* CargoWidget = Cast<UW_GarrisonHealthBar>(UserWidget))
			{
				CargoWidget->ForceHideCargoUI();
			}
		}
	};
	HealthComponent->M_HealthBarWidgetCallbacks.CallbackOnHealthBarReady(
		OnHealthUILoaded, this);
}

void ANomadicVehicle::AdjustSelectionDecalToConversion(const bool bSetToBuildingPosition) const
{
	if (IsValid(SelectionComponent))
	{
		const TPair<UMaterialInterface*, UMaterialInterface*> Materials = SelectionComponent->GetMaterials();
		// Update with the other set of matierals.
		SelectionComponent->UpdateSelectionMaterials(M_SelectionDecalSettings.State2_SelectionDecalMat,
		                                             M_SelectionDecalSettings.Sate2_DeselectionDecalMat);
		// Save the previous set of materials.
		M_SelectionDecalSettings.State2_SelectionDecalMat = Materials.Key;
		M_SelectionDecalSettings.Sate2_DeselectionDecalMat = Materials.Value;
		if (bSetToBuildingPosition)
		{
			SelectionComponent->UpdateDecalScale(M_SelectionDecalSettings.State2_SelectionDecalSize);
			SelectionComponent->SetDecalRelativeLocation(M_SelectionDecalSettings.State2_DecalPosition);
			SelectionComponent->UpdateSelectionArea(
				M_SelectionDecalSettings.State2_AreaSize,
				M_SelectionDecalSettings.State2_AreaPosition);
		}
		else
		{
			SelectionComponent->UpdateDecalScale(M_SelectionDecalSettings.State1_SelectionDecalSize);
			SelectionComponent->SetDecalRelativeLocation(M_SelectionDecalSettings.State1_DecalPosition);
			SelectionComponent->UpdateSelectionArea(
				M_SelectionDecalSettings.State1_AreaSize,
				M_SelectionDecalSettings.State1_AreaPosition);
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError("SelectionComponent is null!"
			"\n In function: ANomadicVehicle::AdjustSelectionDecalToConversion"
			"For nomadic vehicle: " + GetName());
	}
}

void ANomadicVehicle::OnStartConvertToVehicle_HandleInstanceSpecificComponents()
{
	// Disable Training if this nomadic vehicle has a training component.
	// This component will now no longer use the progress bar; make sure this happens before the bar is set
	// for the conversion by the vehicle.
	SetTrainingEnabled(false);
	SetCargoEnabled(false);
	SetReinforcementPointActive(false);
	// If we have an airbase owner and aircraft are inside, force them to takeoff first.
	if (GetIsValidAircraftOwnerComp())
	{
		// With a baked deploy the VAT mesh carries the closed roof; the real roof is hidden instead of re-skinned.
		const bool bHasDeployAnimation = GetIsValidDeployAnimationComponent()
			&& M_DeployAnimationComponent->GetHasDeployAnimation();
		M_AircraftOwnerComp->OnPackUpAirbaseStart(bHasDeployAnimation ? nullptr : M_ConstructionAnimationMaterial);
	}

	// Disable DropOff of resources.
	SetResourceDropOffActive(false);
}

void ANomadicVehicle::OnCancelledConvertToVehicle_HandleInstanceSpecificComponents()
{
	SetTrainingEnabled(true);
	SetCargoEnabled(true);
	SetReinforcementPointActive(true);
	SetResourceDropOffActive(true);
}

// Converted to vehicle
void ANomadicVehicle::OnFinishedConvertingToVehicle()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	FResourceConversionHelper::OnNomadicExpanded(this, false);
	// A very short pack-up can end before the delayed attachment removal ran.
	if (CancelPendingAttachmentRemoval())
	{
		DestroyAllBuildingAttachments();
	}

	if (not IsValid(M_ConversionProgressBar) || not IsValid(PlayerController) || not IsValid(BuildingMeshComponent))
	{
		RTSFunctionLibrary::ReportError("M_ConversionProgressBar, PlayerController or BuildingMeshComponent is null!"
			"\n In function: ANomadicVehicle::OnFinishedConvertingToVehicle"
			"For nomadic vehicle: " + GetName());
		return;
	}

	M_NomadStatus = ENomadStatus::Truck;
	// Pack up all building expansions.
	FinishPackUpAllExpansions();
	OnFinishedConvertingToVehicle_HandleInstanceSpecificComponents();

	M_ConversionProgressBar->StopProgressBar();
	if (GetIsValidDeployAnimationComponent())
	{
		M_DeployAnimationComponent->StopAndHide();
	}
	// Show the vehicle mesh
	SetDisableChaosVehicleMesh(false);

	// hide the building mesh.
	BuildingMeshComponent->SetVisibility(false);
	BuildingMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FNomadicVehicleNavFootprint::SetFootprintEnabled(*this, false);

	// free up the command queue, important to call this after the status is set to truck as otherwise the
	// terminate conversion command will trigger because enableing the queue will clear it first -> Sets unit to idle.
	SetCommandQueueEnabled(true);

	if (PlayerController && PlayerController->GetMainMenuUI())
	{
		// Update Game UI.
		PlayerController->TruckConverted(this, false);
	}

	// Move Truck UI back in place.
	MoveTruckUIWithLocalOffsets(false);

	// Set decal to truck mode.
	AdjustSelectionDecalToConversion(false);

	// Set max health to vehicle health.
	AdjustMaxHealthForConversion(true);
	RestoreMoveAbilityAfterFinishedConvertingToVehicle();

	// Destroy any resource visualisation.
	DestroyAllResourceStorageMeshComponents();

	BP_OnFinishedConvertingToVehicle();
}

void ANomadicVehicle::OnFinishedConvertingToVehicle_HandleInstanceSpecificComponents()
{
	// Evaluating to false is not an error as not all nomadic vehicles have build radii.
	SetRadiusComponentActive(false);
	SetEnergyComponentActive(false);

	if (GetIsValidAircraftOwnerComp())
	{
		M_AircraftOwnerComp->OnPackUpAirbaseComplete();
	}
}

void ANomadicVehicle::RestoreMoveAbilityAfterFinishedConvertingToVehicle()
{
	if (not bM_HasCachedMoveAbilityIndex && not bM_HasCachedReverseMoveAbilityIndex)
	{
		return;
	}

	bool bMoveAbilityAlreadyExists = false;
	bool bReverseMoveAbilityAlreadyExists = false;
	for (const FUnitAbilityEntry& CurrentAbility : GetUnitAbilityEntries())
	{
		if (CurrentAbility.AbilityId == EAbilityID::IdMove)
		{
			bMoveAbilityAlreadyExists = true;
		}
		if (CurrentAbility.AbilityId == EAbilityID::IdReverseMove)
		{
			bReverseMoveAbilityAlreadyExists = true;
		}
	}

	const bool bCanRestoreMoveAbility = bM_HasCachedMoveAbilityIndex && not bMoveAbilityAlreadyExists;
	const bool bCanRestoreReverseMoveAbility = bM_HasCachedReverseMoveAbilityIndex && not bReverseMoveAbilityAlreadyExists;

	if (bCanRestoreMoveAbility && bCanRestoreReverseMoveAbility)
	{
		const bool bRestoreMoveFirst = M_CachedMoveAbilityIndex <= M_CachedReverseMoveAbilityIndex;
		if (bRestoreMoveFirst)
		{
			if (not AddAbility(EAbilityID::IdMove, M_CachedMoveAbilityIndex))
			{
				RTSFunctionLibrary::ReportError("Failed to restore move ability for nomadic vehicle after conversion."
					"\n At function: ANomadicVehicle::RestoreMoveAbilityAfterFinishedConvertingToVehicle"
					"\n For nomadic vehicle: " + GetName());
			}
			if (not AddAbility(EAbilityID::IdReverseMove, M_CachedReverseMoveAbilityIndex))
			{
				RTSFunctionLibrary::ReportError("Failed to restore reverse move ability for nomadic vehicle after conversion."
					"\n At function: ANomadicVehicle::RestoreMoveAbilityAfterFinishedConvertingToVehicle"
					"\n For nomadic vehicle: " + GetName());
			}
		}
		else
		{
			if (not AddAbility(EAbilityID::IdReverseMove, M_CachedReverseMoveAbilityIndex))
			{
				RTSFunctionLibrary::ReportError("Failed to restore reverse move ability for nomadic vehicle after conversion."
					"\n At function: ANomadicVehicle::RestoreMoveAbilityAfterFinishedConvertingToVehicle"
					"\n For nomadic vehicle: " + GetName());
			}
			if (not AddAbility(EAbilityID::IdMove, M_CachedMoveAbilityIndex))
			{
				RTSFunctionLibrary::ReportError("Failed to restore move ability for nomadic vehicle after conversion."
					"\n At function: ANomadicVehicle::RestoreMoveAbilityAfterFinishedConvertingToVehicle"
					"\n For nomadic vehicle: " + GetName());
			}
		}
	}
	else
	{
		if (bCanRestoreMoveAbility && not AddAbility(EAbilityID::IdMove, M_CachedMoveAbilityIndex))
		{
			RTSFunctionLibrary::ReportError("Failed to restore move ability for nomadic vehicle after conversion."
				"\n At function: ANomadicVehicle::RestoreMoveAbilityAfterFinishedConvertingToVehicle"
				"\n For nomadic vehicle: " + GetName());
		}
		if (bCanRestoreReverseMoveAbility && not AddAbility(EAbilityID::IdReverseMove, M_CachedReverseMoveAbilityIndex))
		{
			RTSFunctionLibrary::ReportError("Failed to restore reverse move ability for nomadic vehicle after conversion."
				"\n At function: ANomadicVehicle::RestoreMoveAbilityAfterFinishedConvertingToVehicle"
				"\n For nomadic vehicle: " + GetName());
		}
	}

	bM_HasCachedMoveAbilityIndex = false;
	M_CachedMoveAbilityIndex = INDEX_NONE;
	bM_HasCachedReverseMoveAbilityIndex = false;
	M_CachedReverseMoveAbilityIndex = INDEX_NONE;
}

void ANomadicVehicle::SetDisableChaosVehicleMesh(const bool bDisable)
{
	if (IsValid(ChassisMesh))
	{
		ChassisMesh->SetVisibility(!bDisable);
		ChassisMesh->SetGenerateOverlapEvents(!bDisable);
		if (bDisable)
		{
			ChassisMesh->SetSimulatePhysics(false);
			ChassisMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			return;
		}
		// Collision first: without it the engine does not let the mesh follow its physics body, and out of view,
		// where the mesh does not tick, nothing makes up for that. The truck then stood still while its body drove off.
		ChassisMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		ChassisMesh->SetSimulatePhysics(true);
	}
}

void ANomadicVehicle::SetTrainingEnabled(const bool bSetEnabled)
{
	UTrainerComponent* TrainingComp = GetTrainerComponent();
	if (IsValid(TrainingComp))
	{
		TrainingComp->SetTrainingEnabled(bSetEnabled);
	}
}

void ANomadicVehicle::SetCargoEnabled(const bool bSetEnabled) const
{
	if (not IsValid(M_CargoComp))
	{
		return;
	}
	M_CargoComp->SetIsEnabled(bSetEnabled);
	if (bSetEnabled)
	{
		M_CargoComp->SetupCargo(BuildingMeshComponent,
		                        CargoSettings.MaxSupportedSquads,
		                        CargoSettings.CargoPositionsOffset,
		                        EGarrisonSeatsTextType::Units,
		                        true
		);
	}
}

void ANomadicVehicle::AdjustMaxHealthForConversion(const bool bSetToTruckMaxHealth) const
{
	if (!IsValid(HealthComponent))
	{
		return;
	}
	if (bSetToTruckMaxHealth)
	{
		HealthComponent->InitHealthAndResistance(M_TruckHealthData, M_TruckMaxHealth);
	}
	else
	{
		HealthComponent->InitHealthAndResistance(M_BuildingHealthData, M_BuildingMaxHealth);
	}
}

USoundCue* ANomadicVehicle::PickConstructionSound()
{
	if (M_ConstructionSounds.IsEmpty())
	{
		return nullptr;
	}
	int32 RandomIndex;
	do
	{
		RandomIndex = FMath::RandRange(0, M_ConstructionSounds.Num() - 1);
	}
	while (RandomIndex == M_LastPlayedSoundIndex && M_ConstructionSounds.Num() > 1);

	M_LastPlayedSoundIndex = RandomIndex;
	return M_ConstructionSounds[RandomIndex];
}

void ANomadicVehicle::PlayRandomConstructionSound()
{
	USoundAttenuation* Auten = RTSFunctionLibrary::CreateSoundAttenuation(4000);
	if (M_ConstructionSounds.Num() > 0 && PlayerController)
	{
		USoundCue* RandomSound = PickConstructionSound();
		UGameplayStatics::PlaySoundAtLocation(this, RandomSound, GetActorLocation(), FRotator::ZeroRotator, 1.0f, 1.0f,
		                                      0.0f, Auten, nullptr, nullptr);
	}
}

void ANomadicVehicle::SetResourceDropOffActive(const bool bIsActive) const
{
	if (IsValid(M_ResourceDropOff))
	{
		M_ResourceDropOff->SetIsDropOffActive(bIsActive);
	}
}

void ANomadicVehicle::SetEnergyComponentActive(const bool bIsActive) const
{
	if (IsValid(M_EnergyComp))
	{
		M_EnergyComp->SetEnabled(bIsActive);
	}
}

void ANomadicVehicle::SetRadiusComponentActive(const bool bIsActive) const
{
	if (IsValid(M_RadiusComp))
	{
		M_RadiusComp->SetEnabled(bIsActive);
	}
}

void ANomadicVehicle::SetReinforcementPointActive(const bool bIsActive) const
{
	if (IsValid(M_ReinforcementPoint))
	{
		M_ReinforcementPoint->SetReinforcementEnabled(bIsActive);
	}
}

void ANomadicVehicle::SetBuildingTurretRegistered(ACPPTurretsMaster* BuildingTurret, const bool bRegister)
{
	if (not IsValid(BuildingTurret))
	{
		return;
	}
	if (bRegister)
	{
		SetupTurret(BuildingTurret);
		return;
	}
	RemoveTurret(BuildingTurret);
}

void ANomadicVehicle::StartAsBuildingAt(const FTransform& Site)
{
	bStartAsConvertedToBuilding = true;
	M_BuildingTransform = Site;
}

void ANomadicVehicle::StartAsConvertedBuilding()
{
	if (bKeepPlacedRotationAsBuilding)
	{
		M_BuildingTransform = GetActorTransform();
	}
	OnFinishedStandaloneRotation();
}

#if RTS_WITH_SHIPPING_MAP_TESTS || RTS_WITH_MAP_TESTS
bool ANomadicVehicle::ShippingTest_ForceFinishConversionToBuilding()
{
	if (M_NomadStatus == ENomadStatus::Building)
	{
		return true;
	}

	if (M_NomadStatus == ENomadStatus::Truck || M_NomadStatus == ENomadStatus::CreatingTruck)
	{
		return false;
	}

	if (M_NomadStatus == ENomadStatus::CreatingBuildingRotating)
	{
		OnFinishedStandaloneRotation();
	}

	if (M_NomadStatus == ENomadStatus::CreatingBuildingTruckAnim)
	{
		FinishTruckPhase();
	}

	if (M_NomadStatus != ENomadStatus::CreatingBuildingMeshAnim)
	{
		return M_NomadStatus == ENomadStatus::Building;
	}

	if (GetIsValidDeployAnimationComponent())
	{
		M_DeployAnimationComponent->StopAndHide();
	}
	OnDeployAnimationFinished();
	return M_NomadStatus == ENomadStatus::Building;
}
#endif

bool ANomadicVehicle::GetIsValidAircraftOwnerComp() const
{
	if (IsValid(M_AircraftOwnerComp))
	{
		return true;
	}
	// Not an error: many vehicles do not support aircraft.
	return false;
}

bool ANomadicVehicle::UseTrainingPreview() const
{
	if (not IsValid(M_TrainerComponent))
	{
		return false;
	}
	return M_TrainerComponent->GetUseTrainingPreview();
}

void ANomadicVehicle::AnnounceConversion() const
{
	if (not GetIsValidRTSComponent() || not GetIsValidPlayerControler())
	{
		return;
	}
	if (not RTSNoticeRouting::RouteUnitAnnouncer(*this, EAnnouncerVoiceLineType::NomadicBuildingConvertedToBuilding))
	{
		return;
	}
	PlayerController->PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::NomadicBuildingConvertedToBuilding, true, true);
}

float ANomadicVehicle::GetConstructionTimeInPlayRate() const
{
	// Assume AnimationFPS is the frame rate the animation was authored at.
	constexpr float AnimationFPS = 30.f;
	const float MontageDuration = M_ConstructionFrames / AnimationFPS;

	// Calculate the play rate required to play the montage over m_ConstructionTime seconds.
	const float PlayRate = MontageDuration / M_ConstructionMontageTime;
	return PlayRate;
}

UTrainerComponent* ANomadicVehicle::GetTrainerComponent()
{
	return M_TrainerComponent;
}

void ANomadicVehicle::SetAINomadicVehicle(AAINomadicVehicle* NewAINomadicVehicle)
{
	if (IsValid(NewAINomadicVehicle))
	{
		AINomadicVehicle = NewAINomadicVehicle;
		return;
	}

	RTSFunctionLibrary::ReportNullErrorInitialisation(this, "AINomadicVehicle", "SetAINomadicVehicle");
}

bool ANomadicVehicle::GetIsValidAINomadicVehicle() const
{
	if (IsValid(AINomadicVehicle))
	{
		return true;
	}
	// A client holds no AI controllers: nothing is wrong, the host drives the vehicle.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"AINomadicVehicle",
		"GetIsValidAINomadicVehicle",
		this);
	return false;
}

void ANomadicVehicle::MoveToBuildingLocationForConstruction()
{
	if (not GetIsValidAINomadicVehicle())
	{
		CancelBuildingConstructionAfterMoveFailure();
		return;
	}

	AINomadicVehicle->SetBuildingLocation(M_PendingBuildingLocation);
	if (AINomadicVehicle->GetIsControlledPawnAtBuildingLocation())
	{
		OnMoveToBuildingLocationSucceeded();
		return;
	}

	ExecuteTrackedMoveWithNavSettleDelayForAbility(
		M_PendingBuildingLocation,
		false,
		EAbilityID::IdCreateBuilding,
		AINomadicVehicle->GetConstructionAcceptanceRad());
}

void ANomadicVehicle::OnMoveToBuildingLocationSucceeded()
{
	M_BuildingMoveFailureCount = 0;
	bM_IsMovingToBuildingLocation = false;
	StartBuildingConstruction();
}

void ANomadicVehicle::OnMoveToBuildingLocationFailed()
{
	constexpr int32 MaxBuildingMoveFailuresBeforeCancel = 2;
	M_BuildingMoveFailureCount++;
	if (M_BuildingMoveFailureCount < MaxBuildingMoveFailuresBeforeCancel)
	{
		MoveToBuildingLocationForConstruction();
		return;
	}

	CancelBuildingConstructionAfterMoveFailure();
}

void ANomadicVehicle::CancelBuildingConstructionAfterMoveFailure()
{
	RTSFunctionLibrary::ReportError(
		"Nomadic vehicle failed to move to its building construction location twice; cancelling construction."
		"\n Nomadic vehicle: " + GetName());
	bM_IsMovingToBuildingLocation = false;
	SetUnitToIdle();
}

UStaticMeshComponent* ANomadicVehicle::GetAttachToMeshComponent() const
{
	return BuildingMeshComponent;
}

#include "RTS_Survival/Game/Net/Players/RTSOwnerSockets.inl"

float ANomadicVehicle::GetUnitRepairRadius()
{
	if (M_NomadStatus == ENomadStatus::Building)
	{
		if (!IsValid(M_BuildingMesh))
		{
			RTSFunctionLibrary::ReportError(
				"Attempted to get repair radius of nomadic vehicle in building mode "
				"but the building mesh is not valid!");
			return Super::GetUnitRepairRadius();
		}

		// Pull the box half-extents (X,Y,Z) from the mesh bounds
		// Return the average over x and y.
		const FVector HalfExtents = M_BuildingMesh->GetBounds().BoxExtent;
		const float AvgXYRadius = 0.5f * (HalfExtents.X + HalfExtents.Y);
		return AvgXYRadius;
	}

	return Super::GetUnitRepairRadius();
}


void ANomadicVehicle::OnTrainingProgressStartedOrResumed(const FTrainingOption& StartedOption)
{
	BpOnTrainingProgressStartedOrResumed(StartedOption);
	// A field defense is built at its planned spot on the map; the building shows no preview of it.
	const bool bIsFieldDefense = StartedOption.UnitType == EAllUnitType::UNType_BuildingExpansion;
	if (UseTrainingPreview() && not bIsFieldDefense)
	{
		M_TrainingPreviewHelper.OnStartOrResumeTraining(StartedOption, this);
	}
	FNomadicAttachmentHelpers::StartAttachmentsMontages(&M_SpawnedAttachments);
}

void ANomadicVehicle::OnTrainingItemAddedToQueue(const FTrainingOption& AddedOption)
{
	// If this is an aircraft, reserve a bay
	if (AddedOption.UnitType == EAllUnitType::UNType_Aircraft && GetIsValidAircraftOwnerComp())
	{
		const EAircraftSubtype Sub = static_cast<EAircraftSubtype>(AddedOption.SubtypeValue);
		const bool bReserved = M_AircraftOwnerComp->OnAircraftTrainingStart(Sub);
		if (not bReserved)
		{
			RTSFunctionLibrary::ReportError("Airbase full: cannot reserve bay for queued aircraft."
				"\n This should not happen as the training item should have been disabled by requirement"
				"on a full airfield!");
		}
	}
}


void ANomadicVehicle::OnTrainingComplete(const FTrainingOption& CompletedOption, AActor* SpawnedUnit)
{
	// Reset preview FIRST to avoid hiding the next preview that may be started by the BP callback.
	if (UseTrainingPreview())
	{
		M_TrainingPreviewHelper.OnTrainingCompleted(CompletedOption);
	}

	BPOnTrainingComplete(CompletedOption);
	FNomadicAttachmentHelpers::StopAttachmentsMontages(&M_SpawnedAttachments);

	if (CompletedOption.UnitType != EAllUnitType::UNType_Aircraft)
	{
		return;
	}

	if (not GetIsValidAircraftOwnerComp())
	{
		RTSFunctionLibrary::ReportError("Training produced an aircraft but this vehicle has no AircraftOwnerComp!");
		return;
	}

	AAircraftMaster* Aircraft = Cast<AAircraftMaster>(SpawnedUnit);
	if (not IsValid(Aircraft))
	{
		RTSFunctionLibrary::ReportError("OnTrainingComplete expected AAircraftMaster but got something else.");
		return;
	}

	const EAircraftSubtype Sub = static_cast<EAircraftSubtype>(CompletedOption.SubtypeValue);
	const bool bAssigned = M_AircraftOwnerComp->OnAircraftTrained(Aircraft, Sub);
	if (not bAssigned)
	{
		RTSFunctionLibrary::ReportError("OnAircraftTrained failed to assign bay (unexpected).");
	}
}

void ANomadicVehicle::OnTrainingCancelled(const FTrainingOption& CancelledOption, const bool bRemovedActiveItem)
{
	if (CancelledOption.UnitType == EAllUnitType::UNType_Aircraft && GetIsValidAircraftOwnerComp())
	{
		const EAircraftSubtype Sub = static_cast<EAircraftSubtype>(CancelledOption.SubtypeValue);
		M_AircraftOwnerComp->OnAircraftTrainingCancelled(Sub);
	}

	if (not bRemovedActiveItem)
	{
		// Inactive item cancelled -> leave preview invariant.
		return;
	}

	// Reset preview FIRST to avoid hiding the next preview that may be started by the BP callback.
	if (UseTrainingPreview())
	{
		M_TrainingPreviewHelper.OnActiveTrainingCancelled(CancelledOption);
	}

	BPOnTrainingCancelled(CancelledOption);
	FNomadicAttachmentHelpers::StopAttachmentsMontages(&M_SpawnedAttachments);
}

void ANomadicVehicle::OnResourceStorageChanged(int32 PercentageResourcesFilled, const ERTSResourceType ResourceType)
{
	if (M_NomadStatus == ENomadStatus::Building)
	{
		UpdateResourceVisualsForType(ResourceType, PercentageResourcesFilled);
		OnResourceStorageChangedBP(PercentageResourcesFilled, ResourceType);
	}
}

void ANomadicVehicle::InitResourceStorageLevels(
	const TMap<ERTSResourceType, FResourceStorageLevels> HighToLowLevelsPerResource,
	const TMap<ERTSResourceType, FName> ResourceToSocketMap)
{
	M_HighToLowLevelsPerResource = HighToLowLevelsPerResource;
	M_ResourceToSocketMap = ResourceToSocketMap;

	TArray<ERTSResourceType> ResourcesToCheck = {
		ERTSResourceType::Resource_Radixite,
		ERTSResourceType::Resource_Metal,
		ERTSResourceType::Resource_VehicleParts
	};
	for (auto EachSupportedResource : ResourcesToCheck)
	{
		if (M_HighToLowLevelsPerResource.Find(EachSupportedResource)
			&& !M_ResourceToSocketMap.Find(EachSupportedResource))
		{
			RTSFunctionLibrary::ReportError(
				"ResourceToSocketMap is missing a key for a supported resource type in "
				"InitResourceStorageLevels for nomadic vehicle: " + GetName() +
				"\n Missing socket resource type: " + UEnum::GetValueAsString(EachSupportedResource));
		}
		if (!M_HighToLowLevelsPerResource.Find(EachSupportedResource)
			&& M_ResourceToSocketMap.Find(EachSupportedResource))
		{
			RTSFunctionLibrary::ReportError(
				"HighToLowLevelsPerResource is missing a key for a supported resource type in "
				"InitResourceStorageLevels for nomadic vehicle: " + GetName() +
				"\n Missing storage levels resource type: " + UEnum::GetValueAsString(EachSupportedResource));
		}
	}

	for (auto& EachResource : M_HighToLowLevelsPerResource)
	{
		// Ensure all mesh references are valid
		for (auto EachLevel : EachResource.Value.StorageLevels)
		{
			if (!IsValid(EachLevel.Mesh))
			{
				RTSFunctionLibrary::ReportError("Mesh reference is not valid for a storage level in "
					"InitResourceStorageLevels for nomadic vehicle: " + GetName() +
					"\n Resource type: " + UEnum::GetValueAsString(EachResource.Key) +
					"\n Level: " + FString::FromInt(EachLevel.Level));
			}
		}

		// Sort levels from highest to lowest
		TArray<FStorageMeshLevel>& Levels = EachResource.Value.StorageLevels;
		Levels.Sort([](const FStorageMeshLevel& A, const FStorageMeshLevel& B)
		{
			return A.Level > B.Level; // descending
		});

		// Verify after sorting that the highest is at index 0
		for (int32 i = 0; i < Levels.Num() - 1; ++i)
		{
			if (Levels[i].Level < Levels[i + 1].Level)
			{
				RTSFunctionLibrary::ReportError(
					"Failed to sort storage levels from high to low in "
					"InitResourceStorageLevels for nomadic vehicle: " + GetName() +
					"\n Resource type: " + UEnum::GetValueAsString(EachResource.Key) +
					"\n Found " + FString::FromInt(Levels[i].Level) + " < " +
					FString::FromInt(Levels[i + 1].Level));
			}
		}
	}
}

void ANomadicVehicle::SetupNomadicHealthData(FResistanceAndDamageReductionData TruckHealthData,
	FResistanceAndDamageReductionData BuildingHealthData, const float TruckMaxHealth, const float BuildingMaxHealth)
{
	M_TruckHealthData = TruckHealthData;
	M_BuildingHealthData = BuildingHealthData;
	M_TruckMaxHealth = TruckMaxHealth;
	M_BuildingMaxHealth = BuildingMaxHealth;
}

void ANomadicVehicle::ApplyBuildingHealthMultiplier(const float HealthMultiplier)
{
	if (HealthMultiplier <= 0.f)
	{
		RTSFunctionLibrary::ReportError(
			"Invalid building health multiplier in ANomadicVehicle::ApplyBuildingHealthMultiplier"
			"\n Vehicle: " + GetName());
		return;
	}

	M_BuildingMaxHealth *= HealthMultiplier;
	if (M_NomadStatus != ENomadStatus::Building)
	{
		return;
	}

	if (not GetIsValidHealthComponent())
	{
		return;
	}

	HealthComponent->SetMaxHealth(M_BuildingMaxHealth);
}

void ANomadicVehicle::UpdateResourceVisualsForType(const ERTSResourceType ResourceType,
                                                   const int32 PercentageResourcesFilled)
{
	// The Soviet HQ shows no stock on its building.
	if (IsValid(RTSComponent) && RTSComponent->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_RusHq)
	{
		return;
	}
	UStaticMesh* MeshForLevel = nullptr;
	if (not M_HighToLowLevelsPerResource.Find(ResourceType))
	{
		RTSFunctionLibrary::ReportError(
			"Cannot update resource visuals on nomadic vehicle as provided type is not supported!"
			"\n type: " + UEnum::GetValueAsString(ResourceType) +
			"\n On Nomadic Vehicle: " + GetName());
		return;
	}
	const FResourceStorageLevels ResourceLevelContainer = M_HighToLowLevelsPerResource[ResourceType];
	for (auto EachLevel : ResourceLevelContainer.StorageLevels)
	{
		if (PercentageResourcesFilled >= EachLevel.Level)
		{
			// Set to highest possible level.
			MeshForLevel = EachLevel.Mesh;
			break;
		}
	}
	// Creates a component on the building mesh if not yet registered.
	SetResourceMeshVisual(MeshForLevel, ResourceType);
}

void ANomadicVehicle::SetResourceMeshVisual(UStaticMesh* Mesh, const ERTSResourceType ResourceType)
{
	if (not M_ResourceLevelComponents.Find(ResourceType))
	{
		CreateResourceStorageMeshComponent(ResourceType);
	}
	M_ResourceLevelComponents[ResourceType]->SetStaticMesh(Mesh);
}

void ANomadicVehicle::CreateResourceStorageMeshComponent(const ERTSResourceType ResourceType)
{
	if (M_ResourceLevelComponents.Find(ResourceType))
	{
		RTSFunctionLibrary::ReportError(
			"Resource Storage Mesh Component is already created for ResourceType: " + UEnum::GetValueAsString(
				ResourceType)
			+ "\n On Nomadic Vehicle: " + GetName() +
			"\n At function CreateResourceStorageMeshComponent");
		return;
	}
	if (not M_ResourceToSocketMap.Find(ResourceType))
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to create resource visualization component for ResourceType: " + UEnum::GetValueAsString(
				ResourceType)
			+ " but no socket name was found in the ResourceToSocketMap!"
			"\n On Nomadic Vehicle: " + GetName());
		return;
	}
	const FName SocketName = M_ResourceToSocketMap[ResourceType];
	if (not IsValid(BuildingMeshComponent) || not BuildingMeshComponent->DoesSocketExist(SocketName))
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to create resource visualization component for ResourceType: " + UEnum::GetValueAsString(
				ResourceType)
			+ " but the socket name was not found on the building mesh component!"
			"\n On Nomadic Vehicle: " + GetName());
		return;
	}
	UStaticMeshComponent* NewMeshComp = NewObject<UStaticMeshComponent>(this, UStaticMeshComponent::StaticClass());
	if (!IsValid(NewMeshComp))
	{
		RTSFunctionLibrary::ReportError("Failed to create resource mesh component!"
			"\n On nomadic vehicle: " + GetName());
		return;
	}


	NewMeshComp->AttachToComponent(
		BuildingMeshComponent,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		SocketName
	);

	NewMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NewMeshComp->SetCanEverAffectNavigation(false);
	NewMeshComp->RegisterComponent();
	M_ResourceLevelComponents.Add(ResourceType, NewMeshComp);
}

void ANomadicVehicle::DestroyAllResourceStorageMeshComponents()
{
	for (auto EachComponent : M_ResourceLevelComponents)
	{
		if (EachComponent.Value.IsValid())
		{
			EachComponent.Value->DestroyComponent();
			continue;
		}
		RTSFunctionLibrary::ReportError("Attempted to call DestroyComponent on ResourceStorageVisualization Component"
			"but it was already Invalid!"
			"\n On Nomadic Vehicle: " + GetName());
	}
	M_ResourceLevelComponents.Empty();
}

void ANomadicVehicle::RestoreResourceStorageVisualisation()
{
	if (not IsValid(M_ResourceDropOff))
	{
		// This nomadic vehicle is not a DropOff
		return;
	}
	// For each resource in the DropOffComponent restore the visualisation of the resource.
	TMap<ERTSResourceType, FHarvesterCargoSlot> Capacity = M_ResourceDropOff->GetResourceDropOffCapacity();
	for (auto EachCargoSlot : Capacity)
	{
		const int32 Percentage = EachCargoSlot.Value.GetPercentageFilled();
		if (Percentage >= 0)
		{
			UpdateResourceVisualsForType(EachCargoSlot.Key, Percentage);
		}
	}
}

void ANomadicVehicle::SetupChassisMeshCollision()
{
	if (IsValid(RTSComponent))
	{
		FRTS_CollisionSetup::SetupNomadicMovementMeshCollision(ChassisMesh, RTSComponent->GetOwningPlayer());
	}
}


bool ANomadicVehicle::GetIsValidDeployAnimationComponent() const
{
	if (IsValid(M_DeployAnimationComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_DeployAnimationComponent",
	                                                      "GetIsValidDeployAnimationComponent", this);
	return false;
}

void ANomadicVehicle::OnDeployAnimationFinished()
{
	// Only the deploy in progress finishes; a stale callback must not turn a truck or a packing building back into one.
	if (M_NomadStatus != ENomadStatus::CreatingBuildingMeshAnim)
	{
		return;
	}
	if (IsValid(BuildingMeshComponent))
	{
		BuildingMeshComponent->SetVisibility(true);
	}
	OnFinishedConvertingToBuilding();
}

void ANomadicVehicle::OnPackUpAnimationFinished()
{
	if (M_NomadStatus != ENomadStatus::CreatingTruck)
	{
		return;
	}
	OnFinishedConvertingToVehicle();
}

void ANomadicVehicle::ScheduleAttachmentRemovalForPackUp()
{
	// Fraction of the pack-up after which the attachments go: the end-of-deploy cover bursts sit at progress ~0.985,
	// so by 3 % into the pack-up their smoke has fired and hides the attachments disappearing.
	constexpr float AttachmentRemovalPackUpFraction = 0.03f;
	const bool bHasDeployAnimation = GetIsValidDeployAnimationComponent()
		&& M_DeployAnimationComponent->GetHasDeployAnimation();
	UWorld* const World = GetWorld();
	const float RemovalDelaySeconds = M_ConvertToVehicleTime * AttachmentRemovalPackUpFraction;
	if (not bHasDeployAnimation || not IsValid(World) || RemovalDelaySeconds <= 0.f)
	{
		DestroyAllBuildingAttachments();
		return;
	}
	TWeakObjectPtr<ANomadicVehicle> WeakThis(this);
	FTimerDelegate RemoveAttachmentsDelegate;
	RemoveAttachmentsDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->DestroyAllBuildingAttachments();
	});
	World->GetTimerManager().SetTimer(M_PackUpAttachmentRemovalTimerHandle, RemoveAttachmentsDelegate,
	                                  RemovalDelaySeconds, false);
}

bool ANomadicVehicle::CancelPendingAttachmentRemoval()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->GetTimerManager().IsTimerActive(M_PackUpAttachmentRemovalTimerHandle))
	{
		return false;
	}
	World->GetTimerManager().ClearTimer(M_PackUpAttachmentRemovalTimerHandle);
	return true;
}

void ANomadicVehicle::CancelBuildingMeshAnimation()
{
	if (IsValid(BuildingMeshComponent))
	{
		if (GetIsValidDeployAnimationComponent())
		{
			M_DeployAnimationComponent->StopAndHide();
		}

		// Show the vehicle mesh.
		SetDisableChaosVehicleMesh(false);

		// hide the building mesh.
		BuildingMeshComponent->SetVisibility(false);
		BuildingMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FNomadicVehicleNavFootprint::SetFootprintEnabled(*this, false);

		// Move Truck UI back in place.
		MoveTruckUIWithLocalOffsets(false);

		// Add any attachments back on the vehicle.
		OnMeshAnimationCancelled();
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "BuildingMeshComponent", "CancelBuildingMeshAnimation");
	}
}
void ANomadicVehicle::CreateBuildingAttachments()
{
	if (!IsValid(BuildingMeshComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "BuildingMeshComponent", "CreateBuildingAttachments");
		return;
	}
	CreateChildActorAttachments();
	CreateUnloadStation();
	CreateNiagaraAttachments();
	CreateSoundAttachments();
	CreateNavModifierAttachments();
}
void ANomadicVehicle::CreateUnloadStation()
{
	if (not M_UnloadStationClass || not IsValid(M_ResourceDropOff))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const FTransform MeshTransform = BuildingMeshComponent->GetComponentTransform();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AResourceUnloadStation* Station = World->SpawnActor<AResourceUnloadStation>(
		M_UnloadStationClass, MeshTransform.GetLocation(), MeshTransform.Rotator(), SpawnParameters);
	if (not IsValid(Station))
	{
		RTSFunctionLibrary::ReportError("Failed to spawn the unload station of nomadic vehicle: " + GetName());
		return;
	}
	// Its frame is the building mesh's frame: rail, bays and bins are authored in building-mesh centimetres.
	Station->AttachToComponent(BuildingMeshComponent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Station->InitUnloadStation(M_ResourceDropOff, BuildingMeshComponent);
	M_ResourceDropOff->SetUnloadStation(Station);
	M_SpawnedAttachments.Add(Station);
}
void ANomadicVehicle::CreateChildActorAttachments()
{
	for (const auto& [ActorToSpawn, SocketName, Scale] : M_AttachmentsToSpawn)
	{
		if (ActorToSpawn)
		{
			// Attempt to get the transform of the specified socket
			FTransform SocketTransform;
			if (!BuildingMeshComponent->DoesSocketExist(SocketName) ||
				!(SocketTransform = BuildingMeshComponent->GetSocketTransform(SocketName,
				                                                              ERelativeTransformSpace::RTS_World))
				.IsValid())
			{
				continue;
			}
			AActor* SpawnedActor = nullptr;
			if (UWorld* World = GetWorld())
			{
				// Spawn the actor at the socket's location and orientation
				// Flag poles and banners ask for the faction of their owner when they begin play.
				FActorSpawnParameters SpawnParameters;
				SpawnParameters.Owner = this;
				SpawnedActor = World->SpawnActor<AActor>(ActorToSpawn,
				                                         SocketTransform.GetLocation(),
				                                         SocketTransform.GetRotation().Rotator(),
				                                         SpawnParameters);
			}
			if (SpawnedActor)
			{
				// Attach it to the BuildingMeshComponent at the specified socket
				SpawnedActor->AttachToComponent(BuildingMeshComponent,
				                                FAttachmentTransformRules::SnapToTargetNotIncludingScale,
				                                SocketName);
				SpawnedActor->SetActorScale3D(Scale);
				M_SpawnedAttachments.Add(SpawnedActor);
				FRTS_FactionFlags::PaintFlags(
					*SpawnedActor, FRTS_TeamColor::GetTeamColorOfPlayer(this, FRTSPlayers::GetOwningPlayerOfActor(this)));
			}
		}
	}
}
void ANomadicVehicle::CreateNiagaraAttachments()
{
	// Handle Niagara system attachments
	for (const auto& [NiagaraSystemToSpawn, SocketName, Scale] : M_NiagaraAttachmentsToSpawn)
	{
		FTransform SocketTransform = BuildingMeshComponent->GetSocketTransform(
			SocketName, ERelativeTransformSpace::RTS_World);
		if (SocketTransform.IsValid())
		{
			UNiagaraComponent* SpawnedSystem = UNiagaraFunctionLibrary::SpawnSystemAttached(
				NiagaraSystemToSpawn, BuildingMeshComponent, SocketName, FVector(0), FRotator(0),
				Scale, EAttachLocation::SnapToTarget, true, ENCPoolMethod::None, true, true);
			if (SpawnedSystem)
			{
				M_SpawnedNiagaraSystems.Add(SpawnedSystem);
				SpawnedSystem->SetWorldScale3D(Scale);
			}
		}
	}
}
void ANomadicVehicle::CreateSoundAttachments()
{
	// Handle sound cue attachments
	for (const FBuildingSoundAttachment& Attachment : M_SoundAttachmentsToSpawn)
	{
		FTransform SocketTransform = BuildingMeshComponent->GetSocketTransform(
			Attachment.SocketName, ERelativeTransformSpace::RTS_World);
		if (SocketTransform.IsValid())
		{
			UAudioComponent* AudioComponent = UGameplayStatics::SpawnSoundAttached(
				Attachment.SoundCueToSpawn, BuildingMeshComponent, Attachment.SocketName,
				SocketTransform.GetLocation(), SocketTransform.GetRotation().Rotator(),
				EAttachLocation::SnapToTarget); // Assuming Scale.X is used for volume or range scaling.
			if (AudioComponent)
			{
				M_SpawnedSoundCues.Add(AudioComponent);
			}
		}
	}
}
void ANomadicVehicle::CreateNavModifierAttachments()
{
	if (!IsValid(BuildingMeshComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "BuildingMeshComponent", "CreateNavModifierAttachments");
		return;
	}
	for (const FBuildingNavModifierAttachment& Attachment : M_NavModifierAttachmentsToSpawn)
	{
		if (!BuildingMeshComponent->DoesSocketExist(Attachment.SocketName))
		{
			RTSFunctionLibrary::PrintString(
				"Socket not valid for NavModifierAttachment: " + Attachment.SocketName.ToString());
			continue;
		}
		// Create a new Box Component
		UBoxComponent* BoxComponent = NewObject<UBoxComponent>(this);
		if (BoxComponent)
		{
			BoxComponent->AttachToComponent(
				BuildingMeshComponent,
				FAttachmentTransformRules::SnapToTargetNotIncludingScale,
				Attachment.SocketName);
			BoxComponent->SetRelativeScale3D(FVector(1.0f)); // Set to default scale
			BoxComponent->SetBoxExtent(Attachment.Scale * 50.f); // Because BoxExtent is half the size
			BoxComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			BoxComponent->SetCollisionResponseToAllChannels(ECR_Ignore);
			// Block the Pawn channel to prevent navigation
			BoxComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
			// Set up to affect navigation
			BoxComponent->SetCanEverAffectNavigation(true);
			BoxComponent->bDynamicObstacle = true;
			BoxComponent->RegisterComponent();
			M_AttachedNavModifiers.Add(BoxComponent);
		}
	}
}
void ANomadicVehicle::DestroyNavModifierAttachments()
{
	TArray<UBoxComponent*> NavModifiersToDestroy;
	Swap(NavModifiersToDestroy, M_AttachedNavModifiers);
	for (UBoxComponent* BoxComponent : NavModifiersToDestroy)
	{
		if (not IsValid(BoxComponent))
		{
			continue;
		}
		BoxComponent->DestroyComponent();
	}
}
void ANomadicVehicle::DestroyAllBuildingAttachments()
{
	// Detach all batches before any actor/component teardown can re-enter this cleanup.
	TArray<AActor*> AttachmentsToDestroy;
	TArray<UNiagaraComponent*> NiagaraSystemsToDestroy;
	TArray<UAudioComponent*> SoundsToDestroy;
	Swap(AttachmentsToDestroy, M_SpawnedAttachments);
	Swap(NiagaraSystemsToDestroy, M_SpawnedNiagaraSystems);
	Swap(SoundsToDestroy, M_SpawnedSoundCues);
	// Iterate over all the spawned attachment actors and destroy them
	for (AActor* SpawnedActor : AttachmentsToDestroy)
	{
		if (not IsValid(SpawnedActor))
		{
			continue;
		}
		SpawnedActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		if (not IsValid(SpawnedActor))
		{
			continue;
		}
		SpawnedActor->Destroy();
	}
	for (UNiagaraComponent* NiagaraSystem : NiagaraSystemsToDestroy)
	{
		if (not IsValid(NiagaraSystem))
		{
			continue;
		}
		NiagaraSystem->DestroyComponent();
	}
	for (UAudioComponent* Sound : SoundsToDestroy)
	{
		if (not IsValid(Sound))
		{
			continue;
		}
		Sound->DestroyComponent();
	}
	DestroyNavModifierAttachments();
}
bool ANomadicVehicle::GetIsSovietCrew() const
{
	return IsValid(RTSComponent) && RTSComponent->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_RusHq;
}
