// Copyright Bas Blokzijl - All rights reserved.

#include "RTSAsyncSpawner.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "Engine/StreamableManager.h"
#include "Engine/AssetManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/Interface/Trainer.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptionLibrary/TrainingOptionLibrary.h"
#include "RTS_Survival/Interfaces/RTSInterface/RTSUnit.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

ARTSAsyncSpawner::ARTSAsyncSpawner(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer), M_PlayerController(nullptr)
{
	PrimaryActorTick.bCanEverTick = false;
}

bool ARTSAsyncSpawner::CancelActiveLoadRequest(EAsyncRequestType RequestType)
{
	switch (RequestType)
	{
	case EAsyncRequestType::AReq_Bxp:
		{
			if (M_CurrentBxpLoadingHandle.IsValid() && !M_CurrentBxpLoadingHandle->HasLoadCompleted())
			{
				M_CurrentBxpLoadingHandle->CancelHandle();
				M_CurrentBxpLoadingHandle.Reset();
				return true;
			}
		}
		break;
	case EAsyncRequestType::AReq_Training:
		{
			if (M_CurrentTrainingOptionLoadingHandle.IsValid() && !M_CurrentTrainingOptionLoadingHandle->
				HasLoadCompleted())
			{
				M_CurrentTrainingOptionLoadingHandle->CancelHandle();
				M_CurrentTrainingOptionLoadingHandle.Reset();
				return true;
			}
		}
	default:
		break;
	}
	return false;
}

void ARTSAsyncSpawner::BeginPlay()
{
	Super::BeginPlay();
}

void ARTSAsyncSpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelActiveLoadRequest(EAsyncRequestType::AReq_Bxp);
	CancelActiveLoadRequest(EAsyncRequestType::AReq_Training);

	for (TPair<int32, FInstantPlacementBxpBatch>& BatchRequest : M_InstantPlacementRequests)
	{
		if (BatchRequest.Value.Handle.IsValid() && not BatchRequest.Value.Handle->HasLoadCompleted())
		{
			BatchRequest.Value.Handle->CancelHandle();
		}
	}
	M_InstantPlacementRequests.Empty();
	M_SpawnCallbacks.Empty();

	for (TPair<int32, TSharedPtr<FStreamableHandle>>& FieldDefenseLoad : M_FieldDefenseLoadHandles)
	{
		if (FieldDefenseLoad.Value.IsValid() && not FieldDefenseLoad.Value->HasLoadCompleted())
		{
			FieldDefenseLoad.Value->CancelHandle();
		}
	}
	M_FieldDefenseLoadHandles.Empty();

	FAsyncOptionQueueItem QueueItem;
	while (M_TrainingQueue.Dequeue(QueueItem))
	{
	}

	Super::EndPlay(EndPlayReason);
}

void ARTSAsyncSpawner::PostInitializeComponents()
{
	M_TrainingOptionMap.Empty();
	SetupTrainingOptionsFromConfig();

	Super::PostInitializeComponents();
}

void ARTSAsyncSpawner::SetupTrainingOptionsFromConfig()
{
	// Tanks.
	AddTrainingOptionsForTankArray(SetupLightRusVehicles);
	AddTrainingOptionsForTankArray(SetupLightGerVehicles);
	AddTrainingOptionsForTankArray(SetupMediumRusVehicles);
	AddTrainingOptionsForTankArray(SetupMediumGerVehicles);
	AddTrainingOptionsForTankArray(SetupHeavyRusVehicles);
	AddTrainingOptionsForTankArray(SetupHeavyGerVehicles);

	// Squads.
	AddTrainingOptionsForSquadArray(SetupRusSquads);
	AddTrainingOptionsForSquadArray(SetupGerSquads);

	// Nomadics.
	AddTrainingOptionsForNomadicArray(SetupRusNomadics);
	AddTrainingOptionsForNomadicArray(SetupGerNomadics);

	// Aircraft.
	AddTrainingOptionsForAircraftArray(SetupRusAircraft);
	AddTrainingOptionsForAircraftArray(SetupGerAircraft);
}

void ARTSAsyncSpawner::AddTrainingOptionsForTankArray(const TArray<FTankTrainingOptionSetup>& SetupArray)
{
	for (const FTankTrainingOptionSetup& EachEntry : SetupArray)
	{
		if (EachEntry.TankSubtype == ETankSubtype::Tank_None)
		{
			continue;
		}

		const FTrainingOption TrainingOption(
			EAllUnitType::UNType_Tank,
			static_cast<uint8>(EachEntry.TankSubtype));

		AddTrainingOptionMapping(TrainingOption, EachEntry.UnitClass);
	}
}

void ARTSAsyncSpawner::AddTrainingOptionsForSquadArray(const TArray<FSquadTrainingOptionSetup>& SetupArray)
{
	for (const FSquadTrainingOptionSetup& EachEntry : SetupArray)
	{
		if (EachEntry.SquadSubtype == ESquadSubtype::Squad_None)
		{
			continue;
		}

		const FTrainingOption TrainingOption(
			EAllUnitType::UNType_Squad,
			static_cast<uint8>(EachEntry.SquadSubtype));

		AddTrainingOptionMapping(TrainingOption, EachEntry.UnitClass);
	}
}

void ARTSAsyncSpawner::AddTrainingOptionsForNomadicArray(const TArray<FNomadicTrainingOptionSetup>& SetupArray)
{
	for (const FNomadicTrainingOptionSetup& EachEntry : SetupArray)
	{
		if (EachEntry.NomadicSubtype == ENomadicSubtype::Nomadic_None)
		{
			continue;
		}

		const FTrainingOption TrainingOption(
			EAllUnitType::UNType_Nomadic,
			static_cast<uint8>(EachEntry.NomadicSubtype));

		AddTrainingOptionMapping(TrainingOption, EachEntry.UnitClass);
	}
}

void ARTSAsyncSpawner::AddTrainingOptionsForAircraftArray(const TArray<FAircraftTrainingOptionSetup>& SetupArray)
{
	for (const FAircraftTrainingOptionSetup& EachEntry : SetupArray)
	{
		if (EachEntry.AircraftSubtype == EAircraftSubtype::Aircarft_None)
		{
			continue;
		}

		const FTrainingOption TrainingOption(
			EAllUnitType::UNType_Aircraft,
			static_cast<uint8>(EachEntry.AircraftSubtype));

		AddTrainingOptionMapping(TrainingOption, EachEntry.UnitClass);
	}
}

void ARTSAsyncSpawner::AddTrainingOptionMapping(
	const FTrainingOption& TrainingOption,
	const TSoftClassPtr<AActor>& UnitClass)
{
	if (TrainingOption.IsNone())
	{
		RTSFunctionLibrary::ReportError(
			"ARTSAsyncSpawner::AddTrainingOptionMapping - Attempted to add Train_None training option.");
		return;
	}

	if (UnitClass.ToSoftObjectPath().IsNull())
	{
		RTSFunctionLibrary::ReportError(
			"ARTSAsyncSpawner::AddTrainingOptionMapping - UnitClass soft pointer is null for option: "
			+ TrainingOption.GetTrainingName());
		return;
	}

	if (M_TrainingOptionMap.Contains(TrainingOption))
	{
		RTSFunctionLibrary::ReportError(
			"ARTSAsyncSpawner::AddTrainingOptionMapping - Duplicate training option mapping for option: "
			+ TrainingOption.GetTrainingName());
		return;
	}

	M_TrainingOptionMap.Add(TrainingOption, UnitClass);
}

void ARTSAsyncSpawner::InitRTSAsyncSpawner(ACPPController* PlayerController)
{
	M_PlayerController = PlayerController;
	// Error check.
	(void)EnsurePlayerControllerIsValid();
}

UStaticMesh* ARTSAsyncSpawner::SyncGetBuildingExpansionPreviewMesh(EBuildingExpansionType BuildingExpansionType)
{
	if (BxpPreviewMeshMap.Contains(BuildingExpansionType))
	{
		return BxpPreviewMeshMap[BuildingExpansionType];
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"Building expansion type not found in the map! \n At function SyncGetBuildingExpansionPreviewMesh in RTSAsyncSpawner.cpp"
			"number of BuildingExpansionType: " + FString::FromInt(static_cast<int32>(BuildingExpansionType)));
		return nullptr;
	}
}

#if RTS_WITH_SHIPPING_MAP_TESTS
bool ARTSAsyncSpawner::ShippingTest_GetHasBxpPreviewMeshMapping(
	const EBuildingExpansionType BuildingExpansionType) const
{
	const UStaticMesh* const* PreviewMesh = BxpPreviewMeshMap.Find(BuildingExpansionType);
	return PreviewMesh != nullptr && IsValid(*PreviewMesh);
}

bool ARTSAsyncSpawner::ShippingTest_GetHasBxpSpawnClassMapping(
	const EBuildingExpansionType BuildingExpansionType) const
{
	const TSoftClassPtr<ABuildingExpansion>* const BuildingExpansionClass = BuildingExpansionMap.Find(
		BuildingExpansionType);
	return BuildingExpansionClass != nullptr && not BuildingExpansionClass->IsNull();
}

TArray<FTrainingOption> ARTSAsyncSpawner::ShippingTest_GetAllTrainingOptions() const
{
	TArray<FTrainingOption> TrainingOptions;
	M_TrainingOptionMap.GetKeys(TrainingOptions);
	return TrainingOptions;
}
#endif

void ARTSAsyncSpawner::CancelLoadRequestForTrainer(const TWeakObjectPtr<UTrainerComponent> TrainerComponent)
{
	if (TrainerComponent.IsValid())
	{
		FAsyncOptionQueueItem QueueItem;
		bool bTrainerFound = false;
		while (M_TrainingQueue.Dequeue(QueueItem))
		{
			if (QueueItem.Trainer != TrainerComponent)
			{
				M_TrainingQueue.Enqueue(QueueItem);
			}
			else
			{
				bTrainerFound = true;
				break;
			}
		}
		if (!bTrainerFound)
		{
			CancelActiveLoadRequest(EAsyncRequestType::AReq_Training);
			RTSFunctionLibrary::ReportError(
				"we cancel the current load request as the trainer was not found in the queue."
				"\n at function CancelLoadRequestForTrainer in RTSAsyncSpawner.cpp"
				"\n Trainer name: " + TrainerComponent->GetName());
		}
	}
}


bool ARTSAsyncSpawner::EnsurePlayerControllerIsValid() const
{
	if (not IsValid(M_PlayerController))
	{
		RTSFunctionLibrary::ReportError(
			"PlayerController is nullptr in EnsurePlayerControllerIsValid. \n At function EnsurePlayerControllerIsValid in RTSAsyncSpawner.cpp"
			"Class name: ARTSAsyncSpawner. \n failed to set PlayerController reference on init?.");
		return false;
	}
	return true;
}

bool ARTSAsyncSpawner::IsBxpLoadRequestValid(
	const EBuildingExpansionType BuildingExpansionType,
	const TScriptInterface<IBuildingExpansionOwner>& BuildingExpansionOwner) const
{
	if (!BuildingExpansionOwner)
	{
		RTSFunctionLibrary::ReportError("Cannot spawn building async for null owner!"
			"\n at function AsyncSpawnBuildingExpansion in RTSAsyncSpawner.cpp"
			"Spawn request will be ignored.");
		return false;
	}
	if (BuildingExpansionType == EBuildingExpansionType::BXT_Invalid)
	{
		RTSFunctionLibrary::ReportError(
			"Attempt to spawn invalid building expansion type! \n At function AsyncSpawnBuildingExpansion in RTSAsyncSpawner.cpp"
			"\n the function will return without spawning the expansion.");
		return false;
	}
	return true;
}

bool ARTSAsyncSpawner::AsyncSpawnBuildingExpansion(
	const FBxpOptionData& BuildingExpansionTypeData,
	TScriptInterface<IBuildingExpansionOwner> BuildingExpansionOwner,
	const int ExpansionSlotIndex,
	const EAsyncBxpLoadingType BxpLoadingType)
{
	if (!IsBxpLoadRequestValid(BuildingExpansionTypeData.ExpansionType, BuildingExpansionOwner))
	{
		return false;
	}

	if (not BuildingExpansionMap.Contains(BuildingExpansionTypeData.ExpansionType))
	{
		const FString BxpName = Global_GetBxpTypeEnumAsString(BuildingExpansionTypeData.ExpansionType);
		RTSFunctionLibrary::ReportError(
			"Building expansion type not found in the map! \n At function AsyncSpawnBuildingExpansion in RTSAsyncSpawner.cpp"
			"number of BuildingExpansionType: " + BxpName);
		return false;
	}

	const TSoftClassPtr<ABuildingExpansion> AssetClass = BuildingExpansionMap[BuildingExpansionTypeData.ExpansionType];

	// Cancel any previous loading request
	CancelActiveLoadRequest(EAsyncRequestType::AReq_Bxp);

	// If the asset is already loaded, handle it immediately
	if (AssetClass.IsValid())
	{
		OnAsyncBxpLoadComplete(
			AssetClass.ToSoftObjectPath(),
			BuildingExpansionTypeData,
			BuildingExpansionOwner,
			ExpansionSlotIndex,
			BxpLoadingType);
	}
	else
	{
		// Start a new async loading request
		M_CurrentBxpLoadingHandle = M_StreamableManager.RequestAsyncLoad(
			AssetClass.ToSoftObjectPath(),
			FStreamableDelegate::CreateUObject(
				this,
				&ARTSAsyncSpawner::OnAsyncBxpLoadComplete,
				AssetClass.ToSoftObjectPath(),
				BuildingExpansionTypeData,
				BuildingExpansionOwner,
				ExpansionSlotIndex,
				BxpLoadingType));
	}
	return true;
}


void ARTSAsyncSpawner::OnAsyncBxpLoadComplete(
	FSoftObjectPath AssetPath,
	const FBxpOptionData BuildingExpansionTypeData,
	TScriptInterface<IBuildingExpansionOwner> BuildingExpansionOwner,
	const int ExpansionSlotIndex,
	const EAsyncBxpLoadingType BxpLoadingType)
{
	// Reset the handle since the loading is complete
	if (M_CurrentBxpLoadingHandle.IsValid())
	{
		M_CurrentBxpLoadingHandle.Reset();
	}

	// Resolve the loaded asset, attempts to find the object in memory
	UObject* LoadedAsset = AssetPath.ResolveObject();
	// Cast the loaded asset to a UClass to obtain actor class
	UClass* AssetClass = nullptr;
	if (LoadedAsset)
	{
		AssetClass = Cast<UClass>(LoadedAsset);
	}
	if (not LoadedAsset || not AssetClass)
	{
		OnFailedAssetOrClassLoadBxp(LoadedAsset, AssetClass, BuildingExpansionTypeData.ExpansionType);
		OnBuildingExpansionSpawned(nullptr,
		                           BuildingExpansionOwner,
		                           BuildingExpansionTypeData,
		                           ExpansionSlotIndex,
		                           BxpLoadingType);
		return;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(
			"Async Asset Spawner: world is invalid while spawning building expansion: " + Global_GetBxpTypeEnumAsString(
				BuildingExpansionTypeData.ExpansionType));
		OnBuildingExpansionSpawned(nullptr,
		                           BuildingExpansionOwner,
		                           BuildingExpansionTypeData,
		                           ExpansionSlotIndex,
		                           BxpLoadingType);
		return;
	}
	// A client spawns no building expansion of its own: the request ends as one whose spawn failed.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		OnBuildingExpansionSpawned(nullptr,
		                           BuildingExpansionOwner,
		                           BuildingExpansionTypeData,
		                           ExpansionSlotIndex,
		                           BxpLoadingType);
		return;
	}

	// Spawn the building expansion actor at the current location of this spawner
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* SpawnedActor = World->SpawnActor<AActor>(
		AssetClass, GetActorLocation(), FRotator::ZeroRotator, SpawnParams);

	// If the actor was spawned successfully, notify the player controller
	if (SpawnedActor)
	{
		OnBuildingExpansionSpawned(
			SpawnedActor, BuildingExpansionOwner, BuildingExpansionTypeData, ExpansionSlotIndex,
			BxpLoadingType);
		return;
	}
	RTSFunctionLibrary::ReportError("Async Asset Spawner: building expansion class loading succeeded but"
		"failed to spawn actor for building expansion: " + Global_GetBxpTypeEnumAsString(
			BuildingExpansionTypeData.ExpansionType));
}

void ARTSAsyncSpawner::OnFailedAssetOrClassLoadBxp(
	const UObject* LoadedAsset,
	const UClass* AssetClass,
	const EBuildingExpansionType ExpansionType) const
{
	const FString IsLoadedAssetValid = LoadedAsset ? TEXT("Valid Loaded Asset") : TEXT("Invalid Loaded Asset");
	const FString IsAssetClassCastValid = AssetClass ? "Valid Asset class casting" : "Invalid Asset class casting";
	const FString ExpansionName = Global_GetBxpTypeEnumAsString(ExpansionType);
	RTSFunctionLibrary::ReportError(
		"Async assets spawner failed to spanw building expansion of type " + ExpansionName +
		"With " + IsLoadedAssetValid + " and " + IsAssetClassCastValid);
}


void ARTSAsyncSpawner::OnBuildingExpansionSpawned(
	AActor* SpawnedActor,
	TScriptInterface<IBuildingExpansionOwner> BuildingExpansionOwner,
	const FBxpOptionData& BxpConstructionRulesAndType,
	const int ExpansionSlotIndex,
	const EAsyncBxpLoadingType BxpLoadingType
) const
{
	if (not EnsurePlayerControllerIsValid())
	{
		return;
	}
	if (not SpawnedActor)
	{
		M_PlayerController->OnBxpSpawnedAsync(nullptr,
		                                      BuildingExpansionOwner,
		                                      BxpConstructionRulesAndType,
		                                      ExpansionSlotIndex,
		                                      BxpLoadingType);
		return;
	}
	if (ABuildingExpansion* BuildingExpansion = Cast<ABuildingExpansion>(SpawnedActor))
	{
		M_PlayerController->OnBxpSpawnedAsync(BuildingExpansion,
		                                      BuildingExpansionOwner,
		                                      BxpConstructionRulesAndType,
		                                      ExpansionSlotIndex, BxpLoadingType);
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"Builing expansion cast failed! \n At function OnBuildingExpansionSpawned in RTSAsyncSpawner.cpp"
			"Class name: ARTSAsyncSpawner. \n Check the BuildingExpansion reference."
			"\n name of spawned actor: " + SpawnedActor->GetName());

		M_PlayerController->OnBxpSpawnedAsync(nullptr,
		                                      BuildingExpansionOwner,
		                                      BxpConstructionRulesAndType,
		                                      ExpansionSlotIndex,
		                                      BxpLoadingType);
	}
}

void ARTSAsyncSpawner::OnAsyncSpawnOptionAtLocationComplete(
	const FSoftObjectPath& AssetPath,
	const FTrainingOption TrainingOption,
	const FVector& Location,
	const int32 ID,
	const int32 SpawnRequestId,
	const FRotator& SpawnRotation,
	const int32 OwningPlayerOverride)
{
	// Resolve the loaded asset
	UObject* LoadedAsset = AssetPath.ResolveObject();
	if (not LoadedAsset)
	{
		RTSFunctionLibrary::ReportError(
			"Failed to resolve loaded asset for TrainingOption: " + TrainingOption.GetTrainingName() +
			"\nAt function OnAsyncSpawnOptionAtLocationComplete in ARTSAsyncSpawner.cpp");
		InvokeSpawnCallback(SpawnRequestId, TrainingOption, nullptr, ID);
		return;
	}

	// Cast the loaded asset to UClass
	UClass* AssetClass = Cast<UClass>(LoadedAsset);
	if (not AssetClass)
	{
		RTSFunctionLibrary::ReportError(
			"Failed to cast loaded asset to UClass for TrainingOption: " + TrainingOption.GetTrainingName()
			+
			"\nAt function OnAsyncSpawnOptionAtLocationComplete in ARTSAsyncSpawner.cpp");
		InvokeSpawnCallback(SpawnRequestId, TrainingOption, nullptr, ID);
		return;
	}

	// Spawn the actor at the provided location
	UWorld* World = GetWorld();
	if (not World)
	{
		InvokeSpawnCallback(SpawnRequestId, TrainingOption, nullptr, ID);
		return;
	}
	AActor* SpawnedActor = SpawnOptionAtLocationForOwner(
		*World, AssetClass, Location, SpawnRotation, OwningPlayerOverride);

	if (not IsValid(SpawnedActor))
	{
		RTSFunctionLibrary::ReportError(
			"Failed to spawn actor for TrainingOption: " + TrainingOption.GetTrainingName() +
			"\nAt function OnAsyncSpawnOptionAtLocationComplete in ARTSAsyncSpawner.cpp");
		InvokeSpawnCallback(SpawnRequestId, TrainingOption, nullptr, ID);
		return;
	}


	// Perform additional setup on the spawned actor if necessary
	if (IRTSUnit* RTSUnit = Cast<IRTSUnit>(SpawnedActor))
	{
		RTSUnit->OnRTSUnitSpawned(true);
		RTSUnit->OnRTSUnitSpawned(false, 1.f, Location);
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"Spawned actor does not implement IRTSUnit for TrainingOption: " + TrainingOption.GetTrainingName() +
			"\nAt function OnAsyncSpawnOptionAtLocationComplete in ARTSAsyncSpawner.cpp");
	}

	InvokeSpawnCallback(SpawnRequestId, TrainingOption, SpawnedActor, ID);
}

AActor* ARTSAsyncSpawner::SpawnOptionAtLocationForOwner(
	UWorld& World,
	UClass* AssetClass,
	const FVector& Location,
	const FRotator& SpawnRotation,
	const int32 OwningPlayerOverride) const
{
	// A client spawns no unit of its own: the request ends as one whose spawn failed, with its callback.
	if (FRTSNetRole::GetIsConnectedClient(&World))
	{
		return nullptr;
	}
	constexpr ESpawnActorCollisionHandlingMethod CollisionHandling =
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	if (FRTSPlayers::IsValidPlayer(OwningPlayerOverride))
	{
		// Sets the owner before BeginPlay and spawns the default controller of a pawn.
		return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			World, AssetClass, FTransform(SpawnRotation, Location), static_cast<uint8>(OwningPlayerOverride),
			CollisionHandling);
	}
	if (OwningPlayerOverride != INDEX_NONE)
	{
		RTSFunctionLibrary::ReportError(
			"Async spawner was asked to spawn a unit for player " + FString::FromInt(OwningPlayerOverride) +
			", which is no player; the unit keeps the owner of its Blueprint.");
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = CollisionHandling;
	AActor* SpawnedActor = World.SpawnActor<AActor>(
		AssetClass, Location, SpawnRotation, SpawnParams);
	if (not IsValid(SpawnedActor))
	{
		return nullptr;
	}
	if (APawn* SpawnedPawn = Cast<APawn>(SpawnedActor))
	{
		SpawnedPawn->SpawnDefaultController();
	}
	return SpawnedActor;
}

void ARTSAsyncSpawner::InvokeSpawnCallback(
	const int32 SpawnRequestId,
	const FTrainingOption& TrainingOption,
	AActor* SpawnedActor,
	const int32 ID)
{
	if (not M_SpawnCallbacks.Contains(SpawnRequestId))
	{
		return;
	}

	FAsyncSpawnCallbackEntry CallbackEntry = M_SpawnCallbacks[SpawnRequestId];
	M_SpawnCallbacks.Remove(SpawnRequestId);

	if (CallbackEntry.CallbackOwner.IsValid() && CallbackEntry.OnSpawnedCallback)
	{
		CallbackEntry.OnSpawnedCallback(TrainingOption, SpawnedActor, ID);
	}
}


bool ARTSAsyncSpawner::IsTrainerNotInQueue(const TWeakObjectPtr<UTrainerComponent> TrainerComponent)
{
	TArray<FAsyncOptionQueueItem> TempQueue;
	bool bTrainerFound = false;

	// Dequeue all items into TempQueue and check if the trainer is present
	FAsyncOptionQueueItem QueueItem;
	while (M_TrainingQueue.Dequeue(QueueItem))
	{
		if (QueueItem.Trainer == TrainerComponent)
		{
			bTrainerFound = true;
			RTSFunctionLibrary::ReportError("Trainer is not unique in async queue!"
				"\n at function AsyncSpawnTrainingOption in RTSAsyncSpawner.cpp"
				"\n Spawn request will be ignored."
				"\n Trainer name: " + TrainerComponent->GetName());
		}
		TempQueue.Add(QueueItem);
	}

	for (const FAsyncOptionQueueItem& Item : TempQueue)
	{
		M_TrainingQueue.Enqueue(Item);
	}
	return !bTrainerFound;
}

bool ARTSAsyncSpawner::AsyncSpawnTrainingOption(
	FTrainingOption TrainingOption,
	const TWeakObjectPtr<UTrainerComponent> TrainerComponent)
{
	if (TrainerComponent.IsValid() && IsTrainerNotInQueue(TrainerComponent))
	{
		FAsyncOptionQueueItem QueueItem;
		QueueItem.TrainingOption = TrainingOption;
		QueueItem.Trainer = TrainerComponent;

		const bool bIsFirstItem = M_TrainingQueue.IsEmpty();
		M_TrainingQueue.Enqueue(QueueItem);
		if (bIsFirstItem)
		{
			LoadNextTrainingOptionInQueue();
		}
		return true;
	}
	return false;
}

bool ARTSAsyncSpawner::AsyncSpawnOptionAtLocation(const FTrainingOption TrainingOption,
                                                  const FVector& Location,
                                                  TWeakObjectPtr<UObject> CallbackOwner,
                                                  const int32 SpawnID, TFunction<void(
	                                                  const FTrainingOption&, AActor* SpawnedActor,
	                                                  const int32 ID)> OnSpawnedCallback,
                                                  const FRotator& OptionalRotation,
                                                  const int32 OwningPlayerOverride)
{
	if (not GetIsSpawnableTrainingOption(TrainingOption, TEXT("AsyncSpawnOptionAtLocation")))
	{
		return false;
	}

	return AsyncSpawnClassAtLocation(M_TrainingOptionMap[TrainingOption], TrainingOption, Location, CallbackOwner,
	                                 SpawnID, OnSpawnedCallback, OptionalRotation, OwningPlayerOverride);
}

bool ARTSAsyncSpawner::GetIsSpawnableTrainingOption(const FTrainingOption& TrainingOption,
                                                    const TCHAR* FunctionName) const
{
	if (TrainingOption.IsNone())
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to spawn Train_None type!\n"
			"At function " + FString(FunctionName) + " in ARTSAsyncSpawner.cpp\n"
			"The function will return without spawning the option.");
		return false;
	}

	if (not M_TrainingOptionMap.Contains(TrainingOption))
	{
		RTSFunctionLibrary::ReportError(
			"Training option type not found in the map!\n"
			"At function " + FString(FunctionName) + " in ARTSAsyncSpawner.cpp\n"
			"Training option name: " + TrainingOption.GetTrainingName());
		return false;
	}
	return true;
}

bool ARTSAsyncSpawner::AsyncSpawnClassAtLocation(const TSoftClassPtr<AActor>& AssetClass,
                                                 const FTrainingOption TrainingOption,
                                                 const FVector& Location,
                                                 TWeakObjectPtr<UObject> CallbackOwner,
                                                 const int32 SpawnID, TFunction<void(
	                                                 const FTrainingOption&, AActor* SpawnedActor,
	                                                 const int32 ID)> OnSpawnedCallback,
                                                 const FRotator& OptionalRotation,
                                                 const int32 OwningPlayerOverride)
{
	if (AssetClass.IsNull())
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to spawn an empty class for TrainingOption: " + TrainingOption.GetTrainingName() +
			"\nAt function AsyncSpawnClassAtLocation in ARTSAsyncSpawner.cpp");
		return false;
	}

	const int32 SpawnRequestId = M_NextSpawnOptionRequestId++;

	FAsyncSpawnCallbackEntry CallbackEntry;
	CallbackEntry.CallbackOwner = CallbackOwner;
	CallbackEntry.OnSpawnedCallback = OnSpawnedCallback;
	M_SpawnCallbacks.Add(SpawnRequestId, CallbackEntry);

	// If the asset is already loaded, handle it immediately
	if (AssetClass.IsValid())
	{
		OnAsyncSpawnOptionAtLocationComplete(
			AssetClass.ToSoftObjectPath(),
			TrainingOption,
			Location,
			SpawnID,
			SpawnRequestId, OptionalRotation, OwningPlayerOverride);
	}
	else
	{
		// Start a new async loading request
		FSoftObjectPath AssetPath = AssetClass.ToSoftObjectPath();
		// A client of a networked match starts loading the class now too; nothing in a standalone game.
		FRTSNetClassUse::NoteClassAboutToBeUsed(this, AssetPath, TrainingOption.UnitType);

		const TWeakObjectPtr<ARTSAsyncSpawner> WeakThis(this);
		FStreamableDelegate Delegate = FStreamableDelegate::CreateLambda(
			[WeakThis, AssetPath, TrainingOption, Location, SpawnID, SpawnRequestId, OptionalRotation,
				OwningPlayerOverride]()
			{
				if (not WeakThis.IsValid())
				{
					return;
				}
				WeakThis->OnAsyncSpawnOptionAtLocationComplete(
					AssetPath,
					TrainingOption,
					Location,
					SpawnID,
					SpawnRequestId,
					OptionalRotation,
					OwningPlayerOverride);
			});

		TSharedPtr<FStreamableHandle> LoadingHandle = M_StreamableManager.RequestAsyncLoad(
			AssetPath,
			Delegate);

		if (not LoadingHandle.IsValid())
		{
			RTSFunctionLibrary::ReportError(
				"Failed to request async load for TrainingOption: " + TrainingOption.GetTrainingName() +
				"\nAt function AsyncSpawnOptionAtLocation in ARTSAsyncSpawner.cpp");
			InvokeSpawnCallback(SpawnRequestId, TrainingOption, nullptr, SpawnID);
			return false;
		}
	}

	return true;
}


void ARTSAsyncSpawner::LoadNextTrainingOptionInQueue()
{
	if (M_TrainingQueue.IsEmpty())
	{
		return;
	}

	const auto [TrainingOption, TrainerComponent] = *M_TrainingQueue.Peek();
	M_TrainingQueue.Pop();

	if (not IsSpawnOptionValid(TrainingOption, TrainerComponent))
	{
		LoadNextTrainingOptionInQueue();
		return;
	}

	if (M_TrainingOptionMap.Contains(TrainingOption))
	{
		const TSoftClassPtr<AActor> AssetClass = M_TrainingOptionMap[TrainingOption];

		// Cancel any previous loading request
		if (CancelActiveLoadRequest(EAsyncRequestType::AReq_Training))
		{
			RTSFunctionLibrary::ReportError(
				"A previous Async option load request was cancelled when the next one was loaded."
				"\n at function LoadNextTrainingOptionInQueue in RTSAsyncSpawner.cpp"
				"\n New (to load) Training option name: " + TrainingOption.GetTrainingName());
		}

		// If the asset is already loaded, handle it immediately
		if (AssetClass.IsValid())
		{
			HandleAsyncTrainingLoadComplete(
				AssetClass.ToSoftObjectPath(),
				TrainingOption,
				TrainerComponent);
		}
		else
		{
			// A client of a networked match starts loading the class now too; nothing in a standalone game.
			FRTSNetClassUse::NoteClassAboutToBeUsed(this, AssetClass.ToSoftObjectPath(), TrainingOption.UnitType);
			// Start a new async loading request
			M_CurrentTrainingOptionLoadingHandle = M_StreamableManager.RequestAsyncLoad(
				AssetClass.ToSoftObjectPath(),
				FStreamableDelegate::CreateUObject(
					this,
					&ARTSAsyncSpawner::HandleAsyncTrainingLoadComplete,
					AssetClass.ToSoftObjectPath(),
					TrainingOption,
					TrainerComponent));
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"Training option type not found in the map! \n At function SpawnNextTrainingOptionInQueue in RTSAsyncSpawner.cpp"
			"\n Training option name: " + TrainingOption.GetTrainingName());
		// Notify the trainer that the training option failed to spawn.
		OnTrainingOptionSpawned(nullptr, TrainerComponent, TrainingOption);
	}
}

bool ARTSAsyncSpawner::IsSpawnOptionValid(
	const FTrainingOption TrainingOption,
	const TWeakObjectPtr<UTrainerComponent> TrainerComponent) const
{
	if (not TrainerComponent.IsValid())
	{
		RTSFunctionLibrary::ReportError("Cannot spawn training option async for null owner!"
			"\n at function SpawnNextTrainingOption in RTSAsyncSpawner.cpp"
			"Spawn request will be ignored."
			"\n Training option name: " + TrainingOption.GetTrainingName());
		return false;
	}
	if (TrainingOption.IsNone())
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to spawn Train_None type! \n At function SpawnNextTrainingOptionInQueue in RTSAsyncSpawner.cpp"
			"\n the function will return without spawning the option.");
		return false;
	}
	return true;
}


void ARTSAsyncSpawner::HandleAsyncTrainingLoadComplete(
	const FSoftObjectPath AssetPath,
	FTrainingOption TrainingOption,
	TWeakObjectPtr<UTrainerComponent> TrainerComponent)
{
	// Reset the handle since the loading is complete
	if (M_CurrentTrainingOptionLoadingHandle.IsValid())
	{
		M_CurrentTrainingOptionLoadingHandle.Reset();
	}
	if (TrainerComponent.IsValid())
	{
		if (AActor* TrainedUnit = AttemptSpawnTrainedAsset(AssetPath, *TrainerComponent.Get()))
		{
			OnTrainingOptionSpawned(TrainedUnit, TrainerComponent, TrainingOption);
		}
		else
		{
			RTSFunctionLibrary::ReportError("Failed to spawn actor for trainer"
				"Trainer name: " + TrainerComponent->GetName()
				+ "TrainingOption: " + TrainingOption.GetTrainingName());
			OnTrainingOptionSpawned(nullptr, TrainerComponent, TrainingOption);
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError("Could not spawn training option for null trainer!"
			"\n at function HandleAsyncTrainingLoadComplete in RTSAsyncSpawner.cpp"
			"Spawn request will be ignored.");
	}
}

void ARTSAsyncSpawner::OnTrainingOptionSpawned(
	AActor* SpawnedActor,
	TWeakObjectPtr<UTrainerComponent> TrainerComponent,
	const FTrainingOption& TrainingOption) const
{
	if (not TrainerComponent.IsValid())
	{
		RTSFunctionLibrary::ReportError("Could not notify invalid trainer component that training option spawned!"
			"\n at function OnTrainingOptionSpawned in RTSAsyncSpawner.cpp"
			"\n TrainingOption: " + TrainingOption.GetTrainingName());
		return;
	}

	UTrainerComponent* StrongTrainerComponent = TrainerComponent.Get();
	if (IsValid(SpawnedActor))
	{
		if (IRTSUnit* RTSUnit = Cast<IRTSUnit>(SpawnedActor))
		{
			RTSUnit->OnRTSUnitSpawned(true);
		}
		else
		{
			RTSFunctionLibrary::ReportError("Could not cast spawned actor to RTS UNIT!"
				"\n No Onspawn disable logic is set."
				"Spawned actor: " + SpawnedActor->GetName()
				+ "Trainer component: " + StrongTrainerComponent->GetName());
		}
	}
	// Teleports the spawned actor to the training socket.
	StrongTrainerComponent->OnOptionSpawned(SpawnedActor, TrainingOption);
}

AActor* ARTSAsyncSpawner::AttemptSpawnTrainedAsset(
	const FSoftObjectPath& AssetPath,
	const UTrainerComponent& TrainerComponent) const
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return nullptr;
	}
	// A client trains no unit of its own: the trainer is told that the spawn failed.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return nullptr;
	}
	// Resolve the loaded asset, attempts to find the object in memory
	UObject* LoadedAsset = AssetPath.ResolveObject();
	if (not LoadedAsset)
	{
		return nullptr;
	}
	// Cast the loaded asset to a UClass to obtain actor class
	UClass* AssetClass = Cast<UClass>(LoadedAsset);
	if (not AssetClass)
	{
		return nullptr;
	}
	// Deferred, so the unit is hidden and without collision before it exists in the world: a unit spawned with
	// collision gets its begin-overlaps (mission trigger areas) in the spawn call itself.
	const FTransform PreSpawnTransform = GetTrainedUnitPreSpawnTransform(TrainerComponent);
	AActor* SpawnedActor = World->SpawnActorDeferred<AActor>(
		AssetClass, PreSpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(SpawnedActor))
	{
		return nullptr;
	}
	HoldTrainedActorHiddenBeforeSpawnFinishes(*SpawnedActor);
	SpawnedActor->FinishSpawning(PreSpawnTransform);
	if (not IsValid(SpawnedActor))
	{
		return nullptr;
	}
	if (APawn* SpawnedPawn = Cast<APawn>(SpawnedActor))
	{
		SpawnedPawn->SpawnDefaultController();
	}
	return SpawnedActor;
}

FTransform ARTSAsyncSpawner::GetTrainedUnitPreSpawnTransform(const UTrainerComponent& TrainerComponent)
{
	FTransform PreSpawnTransform;
	if (TrainerComponent.GetSpawnTransform(PreSpawnTransform))
	{
		PreSpawnTransform.SetScale3D(FVector::OneVector);
		return PreSpawnTransform;
	}
	const AActor* TrainerOwner = TrainerComponent.GetOwner();
	if (IsValid(TrainerOwner))
	{
		return FTransform(FRotator::ZeroRotator, TrainerOwner->GetActorLocation());
	}
	RTSFunctionLibrary::ReportError(
		"Trained unit has no trainer location to pre-spawn at; it is held hidden at the world origin."
		"\n in function ARTSAsyncSpawner::GetTrainedUnitPreSpawnTransform");
	return FTransform::Identity;
}

void ARTSAsyncSpawner::HoldTrainedActorHiddenBeforeSpawnFinishes(AActor& DeferredActor)
{
	if (ASquadController* const SquadController = Cast<ASquadController>(&DeferredActor))
	{
		// The controller keeps its own visibility and collision (nothing restores them on release); its soldiers are
		// what is held, including the ones whose classes finish loading later.
		SquadController->HoldSquadHiddenForTraining();
		return;
	}
	if (Cast<IRTSUnit>(&DeferredActor) == nullptr)
	{
		// Only RTS units show and collide again on release (OnRTSUnitSpawned with bSetDisabled false).
		return;
	}
	DeferredActor.SetActorHiddenInGame(true);
	DeferredActor.SetActorEnableCollision(false);
}

void ARTSAsyncSpawner::AsyncBatchLoadInstantPlaceExpansions(
	TArray<EBuildingExpansionType> TypesToLoad,
	TArray<int32> BxpItemIndices, const TScriptInterface<IBuildingExpansionOwner>& BuildingExpansionOwner,
	TArray<FBxpOptionData> BxpTypesAndConstructionRules)
{
	// Assign a stable ID for this batch
	int32 RequestId = M_NextInstantPlacementRequestId++;

	// Create and store the batch
	FInstantPlacementBxpBatch& Batch = M_InstantPlacementRequests.Add(RequestId);
	Batch.TypesToLoad = MoveTemp(TypesToLoad);
	Batch.Owner = BuildingExpansionOwner;
	Batch.BxpItemIndices = MoveTemp(BxpItemIndices);
	Batch.BxpTypesAndConstructionRules = MoveTemp(BxpTypesAndConstructionRules);

	// Build up the list of asset paths we actually need to load
	TArray<FSoftObjectPath> AssetPaths;
	AssetPaths.Reserve(Batch.TypesToLoad.Num());
	for (EBuildingExpansionType Type : Batch.TypesToLoad)
	{
		if (BuildingExpansionMap.Contains(Type))
		{
			AssetPaths.Add(BuildingExpansionMap[Type].ToSoftObjectPath());
		}
	}

	// Kick off the single, batched async load
	Batch.Handle = M_StreamableManager.RequestAsyncLoad(
		AssetPaths,
		FStreamableDelegate::CreateUObject(
			this,
			&ARTSAsyncSpawner::OnBatchBxpLoadComplete,
			RequestId));
}

void ARTSAsyncSpawner::OnBatchBxpLoadComplete(const int32 RequestId)
{
	// pull out & remove
	FInstantPlacementBxpBatch Batch;
	if (not ExtractAndRemoveBatch(RequestId, Batch))
	{
		RTSFunctionLibrary::ReportError(
			FString::Printf(TEXT("Instant-placement batch request %d was missing when async load completed."), RequestId));
		return;
	}

	if (not Batch.Owner)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Instant‐placement batch canceled: owner no longer valid."));
		return;
	}

	// init results
	TArray<ABuildingExpansion*> SpawnedBxps;
	SpawnedBxps.SetNum(Batch.TypesToLoad.Num());

	// one‐liner per index
	for (int32 i = 0; i < Batch.TypesToLoad.Num(); ++i)
	{
		SpawnedBxps[i] = BatchBxp_TryResolveAndSpawnBxp(Batch.TypesToLoad[i]);
	}

	// final callback
	if (Batch.Owner)
	{
		Batch.Owner->BatchBxp_OnInstantPlacementBxpsSpawned(SpawnedBxps,
		                                                    Batch.BxpItemIndices,
		                                                    Batch.BxpTypesAndConstructionRules,
		                                                    M_PlayerController, Batch.Owner);
	}
}


bool ARTSAsyncSpawner::ExtractAndRemoveBatch(const int32 RequestId, FInstantPlacementBxpBatch& OutBatch)
{
	FInstantPlacementBxpBatch* Batch = M_InstantPlacementRequests.Find(RequestId);
	if (not Batch)
	{
		return false;
	}

	OutBatch = MoveTemp(*Batch);
	M_InstantPlacementRequests.Remove(RequestId);
	return true;
}

UClass* ARTSAsyncSpawner::ResolveExpansionClass(EBuildingExpansionType Type) const
{
	if (not BuildingExpansionMap.Contains(Type))
	{
		RTSFunctionLibrary::ReportError(
			FString::Printf(TEXT("No mapping for expansion type %d"), int(Type)));
		return nullptr;
	}
	auto Path = BuildingExpansionMap[Type].ToSoftObjectPath();
	auto* Loaded = Path.ResolveObject();
	return Loaded ? Cast<UClass>(Loaded) : nullptr;
}

ABuildingExpansion* ARTSAsyncSpawner::BatchBxp_SpawnExpansionActor(UClass* Cls) const
{
	if (not IsValid(Cls))
	{
		return nullptr;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("ARTSAsyncSpawner::BatchBxp_SpawnExpansionActor failed because world is invalid."));
		return nullptr;
	}
	// A client spawns no building expansion of its own: the owner is told that the spawn failed.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* SpawnedActor = World->SpawnActor<AActor>(Cls, GetActorLocation(), FRotator::ZeroRotator, SpawnParams);
	if (not IsValid(SpawnedActor))
	{
		return nullptr;
	}

	return Cast<ABuildingExpansion>(SpawnedActor);
}

ABuildingExpansion* ARTSAsyncSpawner::BatchBxp_TryResolveAndSpawnBxp(EBuildingExpansionType Type) const
{
	UClass* Cls = ResolveExpansionClass(Type);
	if (not Cls)
	{
		RTSFunctionLibrary::ReportError(
			FString::Printf(TEXT("Failed to resolve class for type %d"), int(Type)));
		return nullptr;
	}

	auto* Bxp = BatchBxp_SpawnExpansionActor(Cls);
	if (not Bxp)
	{
		RTSFunctionLibrary::ReportError(
			FString::Printf(TEXT("Failed to spawn Bxp for type %d"), int(Type)));
	}
	return Bxp;
}

bool ARTSAsyncSpawner::AsyncSpawnFieldDefenseExpansion(
	const EBuildingExpansionType BxpType,
	TFunction<void(ABuildingExpansion* SpawnedExpansion)> OnSpawnedCallback)
{
	const TSoftClassPtr<ABuildingExpansion>* const ExpansionClass = BuildingExpansionMap.Find(BxpType);
	if (not ExpansionClass || ExpansionClass->IsNull())
	{
		RTSFunctionLibrary::ReportError("No expansion class mapped for the field defense: "
			+ Global_GetBxpTypeEnumAsString(BxpType) +
			"\n See ARTSAsyncSpawner::AsyncSpawnFieldDefenseExpansion; add it to the BuildingExpansionMap.");
		return false;
	}
	const int32 RequestId = M_NextFieldDefenseRequestId++;
	if (ExpansionClass->IsValid())
	{
		OnFieldDefenseExpansionLoaded(RequestId, BxpType, OnSpawnedCallback);
		return true;
	}

	TWeakObjectPtr<ARTSAsyncSpawner> WeakThis(this);
	const TSharedPtr<FStreamableHandle> LoadHandle = M_StreamableManager.RequestAsyncLoad(
		ExpansionClass->ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda([WeakThis, RequestId, BxpType, OnSpawnedCallback]()
		{
			if (not WeakThis.IsValid())
			{
				OnSpawnedCallback(nullptr);
				return;
			}
			WeakThis->OnFieldDefenseExpansionLoaded(RequestId, BxpType, OnSpawnedCallback);
		}));
	// A load that completed inside the request already ran its callback.
	if (LoadHandle.IsValid() && not LoadHandle->HasLoadCompleted())
	{
		M_FieldDefenseLoadHandles.Add(RequestId, LoadHandle);
	}
	return true;
}

void ARTSAsyncSpawner::OnFieldDefenseExpansionLoaded(
	const int32 RequestId,
	const EBuildingExpansionType BxpType,
	const TFunction<void(ABuildingExpansion* SpawnedExpansion)>& OnSpawnedCallback)
{
	M_FieldDefenseLoadHandles.Remove(RequestId);
	ABuildingExpansion* SpawnedExpansion = BatchBxp_TryResolveAndSpawnBxp(BxpType);
	OnSpawnedCallback(SpawnedExpansion);
}
