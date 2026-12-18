// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "RTS_Survival/Buildings/EnergyComponent/EnergyComp.h"
#include "RTS_Survival/Game/GameSettings/RTSGameSettings.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpConstructionRulesHelpers.h"
#include "RTS_Survival/Game/GameUpdateComponent/RTSGameSettingsHandler.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/UnitData/UnitCost.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
namespace PlayerResourceEnergyConstants
{
	constexpr float MinEnergyStateChangeIntervalSeconds = 2.0f;
	constexpr float EnergyStateChangeCoalesceSeconds = 5.0f;
}
// Sets default values for this component's properties
UPlayerResourceManager::UPlayerResourceManager()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;
	// fill resource mapping.
	M_PlayerResources.Add(ERTSResourceType::Resource_Radixite, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Resource_Metal, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Resource_VehicleParts, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Resource_Fuel, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Resource_Ammo, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Resource_Intel, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::CommanderExp, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Blueprint_Weapon, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Blueprint_Vehicle, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Blueprint_Energy, FRTSResourceStorage{0, 0});
	M_PlayerResources.Add(ERTSResourceType::Blueprint_Construction, FRTSResourceStorage{0, 0});
}


void UPlayerResourceManager::BeginPlay_InitResourceFullCheckTimerManager()
{
	if (UWorld* World = GetWorld())
	{
		FTimerDelegate TimerDel;
		TWeakObjectPtr<UPlayerResourceManager> WeakPlayerResourceManager = this;
		TimerDel.BindLambda([WeakPlayerResourceManager]()
		{
			if (not WeakPlayerResourceManager.IsValid())
			{
				return;
			}

			UPlayerResourceManager* StrongPlayerResourceManager = WeakPlayerResourceManager.Get();
			StrongPlayerResourceManager->OnResourceFullCheck();
		});
		float Interval = DeveloperSettings::GamePlay::Audio::CheckResourceStorageFullInterval;
		World->GetTimerManager().SetTimer(M_ResourceFullCheckTimerManager,
		                                  TimerDel,
		                                  Interval,
		                                  true);
	}
}

void UPlayerResourceManager::OnResourceFullCheck()
{
	switch (M_ResourceFullCheck_ToCheckResource)
	{
	case ERTSResourceType::Resource_None:
		break;
	case ERTSResourceType::Resource_Radixite:
		if (M_PlayerResources.Contains(ERTSResourceType::Resource_Radixite))
		{
			const bool bStorageBiggerThanZero =
				M_PlayerResources[ERTSResourceType::Resource_Radixite].Storage > 0;
			if (bStorageBiggerThanZero && M_PlayerResources[ERTSResourceType::Resource_Radixite].Amount >=
				M_PlayerResources[ERTSResourceType::Resource_Radixite].Storage)
			{
				ResourceFullAnnounce(ERTSResourceType::Resource_Radixite);
			}
			M_ResourceFullCheck_ToCheckResource = ERTSResourceType::Resource_Metal;
		}
		break;
	case ERTSResourceType::Resource_Metal:
		if (M_PlayerResources.Contains(ERTSResourceType::Resource_Metal))
		{
			const bool bStorageBiggerThanZero =
				M_PlayerResources[ERTSResourceType::Resource_Metal].Storage > 0;
			if ( bStorageBiggerThanZero && M_PlayerResources[ERTSResourceType::Resource_Metal].Amount >=
				M_PlayerResources[ERTSResourceType::Resource_Metal].Storage)
			{
				ResourceFullAnnounce(ERTSResourceType::Resource_Metal);
			}
		}
		M_ResourceFullCheck_ToCheckResource = ERTSResourceType::Resource_VehicleParts;
		break;
	case ERTSResourceType::Resource_VehicleParts:
		if (M_PlayerResources.Contains(ERTSResourceType::Resource_VehicleParts))
		{
			const bool bStorageBiggerThanZero =
				M_PlayerResources[ERTSResourceType::Resource_VehicleParts].Storage > 0;
			if ( bStorageBiggerThanZero && M_PlayerResources[ERTSResourceType::Resource_VehicleParts].Amount >=
				M_PlayerResources[ERTSResourceType::Resource_VehicleParts].Storage)
			{
				ResourceFullAnnounce(ERTSResourceType::Resource_VehicleParts);
			}
		}
		M_ResourceFullCheck_ToCheckResource = ERTSResourceType::Resource_Radixite;
		break;
	default:
		M_ResourceFullCheck_ToCheckResource = ERTSResourceType::Resource_Radixite;
		break;
	}
}

void UPlayerResourceManager::ResourceFullAnnounce(const ERTSResourceType ResourceType)
{
	EAnnouncerVoiceLineType VoiceLineType = EAnnouncerVoiceLineType::RadixiteStorageFull;
	bool bIsValidRequest = false;
	switch (ResourceType)
	{
	case ERTSResourceType::Resource_None:
		break;
	case ERTSResourceType::Resource_Radixite:
		bIsValidRequest = true;
		break;
	case ERTSResourceType::Resource_Metal:
		bIsValidRequest = true;
		VoiceLineType = EAnnouncerVoiceLineType::MetalStorageFull;
		break;
	case ERTSResourceType::Resource_VehicleParts:
		bIsValidRequest = true;
		VoiceLineType = EAnnouncerVoiceLineType::VehiclePartsStorageFull;
		break;
	case ERTSResourceType::Resource_Fuel:
		break;
	case ERTSResourceType::Resource_Ammo:
		break;
	case ERTSResourceType::Resource_Intel:
		break;
	case ERTSResourceType::CommanderExp:
		break;
	case ERTSResourceType::Blueprint_Weapon:
		break;
	case ERTSResourceType::Blueprint_Vehicle:
		break;
	case ERTSResourceType::Blueprint_Energy:
		break;
	case ERTSResourceType::Blueprint_Construction:
		break;
	}
	if (bIsValidRequest && GetIsValidPlayerController()
		&& (not FRTSNetRole::GetIsNetworkedMatch(GetWorld()) || RTSNoticeRouting::RouteAnnouncer(*this, uint8(VoiceLineType))))
	{
		M_PlayerController->PlayAnnouncerVoiceLine(VoiceLineType, true, false);
	}
}

void UPlayerResourceManager::CheatAddStorage(const ERTSResourceType Resource, const int32 Amount)
{
	if (M_PlayerResources.Contains(Resource))
	{
		M_PlayerResources[Resource].Storage += Amount;
		M_PlayerResources[Resource].Amount += Amount;
	}
}

void UPlayerResourceManager::AddCustomResourceBonuses(
	const TArray<TPair<ERTSResourceType, int32>>& CustomResourceCardBonuses)
{
	for (auto EachBonus : CustomResourceCardBonuses)
	{
		M_HqResourceBonusesAwaitingHqSpawn.Add(EachBonus);
	}
}

bool UPlayerResourceManager::GetHasEnoughOfResource(const ERTSResourceType Resource, const int32 Amount) const
{
	if (M_PlayerResources.Contains(Resource))
	{
		return M_PlayerResources[Resource].Amount >= Amount;
	}
	RTSFunctionLibrary::ReportError(
		"Error resource not found. \n At function GetHasEnoughOfResource in PlayerResourceManager.cpp."
		"\n Resource: " + Global_GetResourceTypeAsString(Resource));
	return false;
}

bool UPlayerResourceManager::GetHasEnoughEnergy(const int32 Amount) const
{
	const int32 Supply = M_EnergySupply - M_EnergyDemand;
	return Supply - Amount >= 0;
}

void UPlayerResourceManager::SetupPlayerHQDropOffReference(const ANomadicVehicle* PlayerHQ)
{
	if (not IsValid(PlayerHQ) || not IsValid(PlayerHQ->GetResourceDropOff()))
	{
		const FString HQName = IsValid(PlayerHQ) ? PlayerHQ->GetName() : "Invalid";
		const FString DropOffName = IsValid(PlayerHQ)
			                            ? IsValid(PlayerHQ->GetResourceDropOff())
				                              ? PlayerHQ->GetResourceDropOff()->GetName()
				                              : "Invalid HQ->DropOff"
			                            : "Invalid HQ->DropOff";
		RTSFunctionLibrary::ReportError("PlayerHQ or DropOff on HQ is not valid at SetupPlayerHQDropOFFReference!"
			"HQ : " + HQName + " DropOff : " + DropOffName);
		return;
	}
	M_HQDropOff = PlayerHQ->GetResourceDropOff();
}

void UPlayerResourceManager::OnPlayerProfileLoaded_SetupHQResourceBonuses()
{
	if (M_HqResourceBonusesAwaitingHqSpawn.IsEmpty())
	{
		return;
	}
	if (not GetIsValidHQDropOff())
	{
		// Kept for the next call once the HQ is known.
		return;
	}
	AddResourceCardsToHQ(M_HqResourceBonusesAwaitingHqSpawn);
	M_HqResourceBonusesAwaitingHqSpawn.Empty();
}

bool UPlayerResourceManager::GetIsHQDropOffReadyForResources() const
{
	return M_HQDropOff.IsValid() && not M_HQDropOff->GetResourcesSupported().IsEmpty();
}

void UPlayerResourceManager::FillHQDropOffToCapacity()
{
	if (not GetIsValidHQDropOff())
	{
		return;
	}
	// A copy: AddResourcesNotHarvested changes the drop-off's own slots while this loops.
	const TMap<ERTSResourceType, FHarvesterCargoSlot> HQSlots = M_HQDropOff->GetResourceDropOffCapacity();
	for (const TPair<ERTSResourceType, FHarvesterCargoSlot>& EachSlot : HQSlots)
	{
		FRTSResourceStorage* PlayerStorage = M_PlayerResources.Find(EachSlot.Key);
		const int32 MissingAmount = EachSlot.Value.MaxCapacity - EachSlot.Value.CurrentAmount;
		if (not PlayerStorage || MissingAmount <= 0)
		{
			continue;
		}
		PlayerStorage->Amount += MissingAmount;
		M_HQDropOff->AddResourcesNotHarvested(EachSlot.Key, MissingAmount);
	}
}

bool UPlayerResourceManager::GetCanPayForTrainingOption(const FTrainingOption& TrainingOption)
{
	if (not GetIsValidPlayerController())
	{
		return false;
	}
	bool bIsValidData = false;
	TMap<ERTSResourceType, int32> ResourceCosts = GetResourceCostsOfTrainingOption(TrainingOption, bIsValidData);
	if (not bIsValidData)
	{
		ReportInvalidDataError(TrainingOption);
		return false;
	}
	EPlayerError Error = GetCanPayForCost(ResourceCosts);
	if (Error == EPlayerError::Error_None)
	{
		return true;
	}
	M_PlayerController->DisplayErrorMessage(Error);
	return false;
}

bool UPlayerResourceManager::GetCanPayForBxp(const EBuildingExpansionType BxpType)
{
	if (!GetIsValidPlayerController())
	{
		return false;
	}
	const FBxpData BxpData = URTSBlueprintFunctionLibrary::BP_GetPlayerBxpData(BxpType, this);
	const EPlayerError Error = GetCanPayForCost(BxpData.Cost.ResourceCosts);
	if (Error == EPlayerError::Error_None)
	{
		return true;
	}
	M_PlayerController->DisplayErrorMessage(Error);
	return false;
}

void UPlayerResourceManager::RefundBxp(const EBuildingExpansionType BxpType)
{
	if (!GetIsValidPlayerController())
	{
		return;
	}
	const FBxpData BxpData = URTSBlueprintFunctionLibrary::BP_GetPlayerBxpData(BxpType, this);
	(void)RefundCosts(BxpData.Cost.ResourceCosts);
}

bool UPlayerResourceManager::PayForBxp(const EBuildingExpansionType BxpType)
{
	if (not GetIsValidPlayerController())
	{
		return false;
	}

	const FBxpData BxpData = URTSBlueprintFunctionLibrary::BP_GetPlayerBxpData(BxpType, this);
	const EPlayerError Error = GetCanPayForCost(BxpData.Cost.ResourceCosts);
	if (Error != EPlayerError::Error_None)
	{
		M_PlayerController->DisplayErrorMessage(Error);
		return false;
	}

	return PayForCosts(BxpData.Cost.ResourceCosts);
}

EPlayerError UPlayerResourceManager::GetCanPayForCost(const TMap<ERTSResourceType, int32>& Cost) const
{
	int32 MissingAmount = 0;
	const ERTSResourceType ShortResource = GetShortfallForCost(Cost, MissingAmount);
	if (ShortResource == ERTSResourceType::Resource_None)
	{
		return EPlayerError::Error_None;
	}
	// Kept for the error message the caller shows right after this check (ACPPController::DisplayErrorMessage).
	M_LastFailedPaymentResource = ShortResource;
	M_LastFailedPaymentMissingAmount = MissingAmount;
	M_LastFailedPaymentFrame = GFrameCounter;
	return GetPlayerErrorForShortResource(ShortResource);
}

ERTSResourceType UPlayerResourceManager::GetShortfallForCost(const TMap<ERTSResourceType, int32>& Cost,
                                                              int32& OutMissingAmount) const
{
	OutMissingAmount = 0;
	for (const TPair<ERTSResourceType, int32>& EachCost : Cost)
	{
		if (GetHasEnoughOfResource(EachCost.Key, EachCost.Value))
		{
			continue;
		}
		const FRTSResourceStorage* Storage = M_PlayerResources.Find(EachCost.Key);
		const int32 AmountOwned = Storage ? Storage->Amount : 0;
		OutMissingAmount = FMath::Max(0, EachCost.Value - AmountOwned);
		return EachCost.Key;
	}
	return ERTSResourceType::Resource_None;
}

int32 UPlayerResourceManager::GetMissingAmountOfFailedPayment(const ERTSResourceType ResourceType) const
{
	const bool bFailedThisFrame = M_LastFailedPaymentFrame == GFrameCounter;
	if (not bFailedThisFrame || ResourceType != M_LastFailedPaymentResource)
	{
		return 0;
	}
	return M_LastFailedPaymentMissingAmount;
}

EPlayerError UPlayerResourceManager::GetPlayerErrorForShortResource(const ERTSResourceType ResourceType)
{
	switch (ResourceType)
	{
	case ERTSResourceType::Resource_Radixite:
		return EPlayerError::Error_NotEnoughRadixite;
	case ERTSResourceType::Resource_Metal:
		return EPlayerError::Error_NotEnoughMetal;
	case ERTSResourceType::Resource_VehicleParts:
		return EPlayerError::Error_NotEnoughVehicleParts;
	case ERTSResourceType::Resource_Fuel:
		return EPlayerError::Error_NotEnoughtFuel;
	case ERTSResourceType::Resource_Ammo:
		return EPlayerError::Error_NotENoughAmmo;
	case ERTSResourceType::Resource_Intel:
		return EPlayerError::Error_NotEnoughIntel;
	case ERTSResourceType::Blueprint_Weapon:
		return EPlayerError::Error_NotEnoughWeaponBlueprints;
	case ERTSResourceType::Blueprint_Vehicle:
		return EPlayerError::Error_NotEnoughVehicleBlueprints;
	case ERTSResourceType::Blueprint_Energy:
		return EPlayerError::Error_NotEnoughEnergyBlueprints;
	case ERTSResourceType::Blueprint_Construction:
		return EPlayerError::Error_NotEnoughConstructionBlueprints;
	default:
		return EPlayerError::Error_None;
	}
}

ERTSResourceType UPlayerResourceManager::GetShortResourceOfPlayerError(const EPlayerError PlayerError)
{
	switch (PlayerError)
	{
	case EPlayerError::Error_NotEnoughRadixite:
		return ERTSResourceType::Resource_Radixite;
	case EPlayerError::Error_NotEnoughMetal:
		return ERTSResourceType::Resource_Metal;
	case EPlayerError::Error_NotEnoughVehicleParts:
		return ERTSResourceType::Resource_VehicleParts;
	case EPlayerError::Error_NotEnoughtFuel:
		return ERTSResourceType::Resource_Fuel;
	case EPlayerError::Error_NotENoughAmmo:
		return ERTSResourceType::Resource_Ammo;
	case EPlayerError::Error_NotEnoughIntel:
		return ERTSResourceType::Resource_Intel;
	default:
		return ERTSResourceType::Resource_None;
	}
}

TMap<ERTSResourceType, int32> UPlayerResourceManager::GetResourceCostsOfTrainingOption(
	const FTrainingOption& TrainingOption, bool& bIsValidCosts) const
{
	bIsValidCosts = true;
	return FRTS_Statics::GetResourceCostsOfTrainingOption(TrainingOption,
	                                                      bIsValidCosts, this);;
}


bool UPlayerResourceManager::PayForCosts(const TMap<ERTSResourceType, int32>& Costs)
{
	// Do check.
	for (const auto EachCost : Costs)
	{
		if (!GetHasEnoughOfResource(EachCost.Key, EachCost.Value))
		{
			return false;
		}
	}
	for (const auto EachCost : Costs)
	{
		SubtractResource(EachCost.Key, EachCost.Value);
	}
	return true;
}

bool UPlayerResourceManager::RefundCosts(const TMap<ERTSResourceType, int32>& Costs)
{
	bool bFailedToAddAll = false;
	for (const auto EachCost : Costs)
	{
		if (not AddResource(EachCost.Key, EachCost.Value))
		{
			bFailedToAddAll = true;
		}
	}
	return !bFailedToAddAll;
}

bool UPlayerResourceManager::RefundCosts(const FUnitCost& UnitCost)
{
	return RefundCosts(UnitCost.ResourceCosts);
}

void UPlayerResourceManager::PayForCostsNoCheck(const TMap<ERTSResourceType, int32>& Costs)
{
	for (const auto EachCost : Costs)
	{
		SubtractResource(EachCost.Key, EachCost.Value);
	}
}


bool UPlayerResourceManager::AddResource(const ERTSResourceType Resource, const int32 Amount)
{
	if (M_PlayerResources.Contains(Resource))
	{
		// Check if the provided amount fits in storage.
		if (M_PlayerResources[Resource].Amount + Amount <= M_PlayerResources[Resource].Storage)
		{
			M_PlayerResources[Resource].Amount += Amount;
			UpdateDropOffsWithAddedResource(Resource, Amount);
			return true;
		}
		// If the amount does not fit, fill to Max storage.
		const int32 AmountCanBeAdded = M_PlayerResources[Resource].Storage - M_PlayerResources[Resource].Amount;
		M_PlayerResources[Resource].Amount = M_PlayerResources[Resource].Storage;
		UpdateDropOffsWithAddedResource(Resource, AmountCanBeAdded);
		return false;
	}
	RTSFunctionLibrary::ReportError(
		"Error resource not found. \n At function AddResource in PlayerResourceManager.cpp."
		"\n Resource: " + Global_GetResourceTypeAsString(Resource));
	return false;
}

void UPlayerResourceManager::DropOffNoVisualUpdate_AddResource(const ERTSResourceType Resource, const int32 Amount)
{
	if (M_PlayerResources.Contains(Resource))
	{
		// Check if the provided amount fits in storage.
		if (M_PlayerResources[Resource].Amount + Amount <= M_PlayerResources[Resource].Storage)
		{
			M_PlayerResources[Resource].Amount += Amount;
			return;
		}
		RTSFunctionLibrary::ReportError("DropOfff_AddResource; Resources does not fit in storage."
			"\n As the dropoff should have stored this already this is not expected."
			"\n Resource type : " + Global_GetResourceTypeAsString(Resource));
	}
	RTSFunctionLibrary::ReportError(
		"Error resource not found. \n At function AddResource in PlayerResourceManager.cpp."
		"\n Resource: " + Global_GetResourceTypeAsString(Resource));
}

void UPlayerResourceManager::SubtractResource(const ERTSResourceType Resource, const int32 Amount)
{
	if (M_PlayerResources.Contains(Resource))
	{
		if (M_PlayerResources[Resource].Amount >= Amount)
		{
			M_PlayerResources[Resource].Amount -= Amount;
			UpdateDropOffsWithSubtractedResource(Resource, Amount);
		}
		else
		{
			RTSFunctionLibrary::ReportError("Could not subtract resource as player has not enough!"
				"\n Resource: " + Global_GetResourceTypeAsString(Resource));
		}
		return;
	}
	RTSFunctionLibrary::ReportError(
		"Error resource not found. \n At function SubtractResource in PlayerResourceManager.cpp."
		"\n Resource: " + Global_GetResourceTypeAsString(Resource));
}

void UPlayerResourceManager::ApplyResourceCards(const TArray<FUnitCost>& ResourceCards)
{
	// Keep track of the resource bonuses that require the HQ DropOffs visuals to be altered.
	TArray<TPair<ERTSResourceType, int32>> ResourceBonusesToApplyOnHQ;
	for (auto EachCard : ResourceCards)
	{
		// Go through map of resources on card each card; note that a card can contain more than one resource type.
		for (auto EachBonus : EachCard.ResourceCosts)
		{
			if (IsResourceTypeToBeStoredInHQ(EachBonus.Key))
			{
				// Save to apply resources on HQ; create a new pair of resource type and amount.
				ResourceBonusesToApplyOnHQ.Add({EachBonus.Key, EachBonus.Value});
				continue;
			}
			// This resource type can be added immediately.
			ApplyCardResourcesInstantly({EachBonus.Key, EachBonus.Value});
		}
	}
	if (not ResourceBonusesToApplyOnHQ.IsEmpty())
	{
		DetermineHowToApplyHQResourceCards(ResourceBonusesToApplyOnHQ);
	}
}

void UPlayerResourceManager::DetermineHowToApplyHQResourceCards(
	const TArray<TPair<ERTSResourceType, int32>> HqResourceBonuses)
{
	if (not GetIsValidPlayerController())
	{
		RTSFunctionLibrary::ReportError("Failed to setup resource cards on HQ as player controller failed to load."
			"\n See DetermineHowToApplyHQResourceCards in PlayerResourceManager.cpp.");
		return;
	}
	if (M_PlayerController->GetHasPlayerProfileLoaded())
	{
		if (GetIsValidHQDropOff())
		{
			AddResourceCardsToHQ(HqResourceBonuses);
			return;
		}
	}
	// Save the resource bonuses to apply when the HQ is spawned (ACPPController::OnPlayerProfileLoadComplete);
	// appended so mission bonuses already waiting are kept.
	M_HqResourceBonusesAwaitingHqSpawn.Append(HqResourceBonuses);
}


int32 UPlayerResourceManager::GetResourceAmount(const ERTSResourceType Resource) const
{
	if (M_PlayerResources.Contains(Resource))
	{
		return M_PlayerResources[Resource].Amount;
	}
	RTSFunctionLibrary::ReportError("Error resource not found. \n At function GetResource in PlayerResourceManager.cpp."
		"\n Resource: " + Global_GetResourceTypeAsString(Resource));
	return int32();
}

int32 UPlayerResourceManager::GetResourceStorage(ERTSResourceType Resource) const
{
	if (M_PlayerResources.Contains(Resource))
	{
		return M_PlayerResources[Resource].Storage;
	}
	RTSFunctionLibrary::ReportError(
		"Error resource not found. \n At function GetResourceStorage in PlayerResourceManager.cpp."
		"\n Resource: " + Global_GetResourceTypeAsString(Resource));
	return int32();
}

void UPlayerResourceManager::InitializeResourcesSettings(URTSGameSettingsHandler* GameUpdate)
{
	M_PlayerResources[ERTSResourceType::Resource_Fuel].Amount = GameUpdate->GetGameSetting<int32>(
		ERTSGameSetting::StartFuel);
	M_PlayerResources[ERTSResourceType::Resource_Ammo].Amount = GameUpdate->GetGameSetting<int32>(
		ERTSGameSetting::StartAmmo);

	// Initialise blueprint settings.
	M_PlayerResources[ERTSResourceType::Blueprint_Weapon].Storage = GameUpdate->GetGameSetting<int32>(
		ERTSGameSetting::StartBlueprintsStorage);
	M_PlayerResources[ERTSResourceType::Blueprint_Vehicle].Storage = GameUpdate->GetGameSetting<int32>(
		ERTSGameSetting::StartBlueprintsStorage);
	M_PlayerResources[ERTSResourceType::Blueprint_Energy].Storage = GameUpdate->GetGameSetting<int32>(
		ERTSGameSetting::StartBlueprintsStorage);
	M_PlayerResources[ERTSResourceType::Blueprint_Construction].Storage = GameUpdate->GetGameSetting<int32>(
		ERTSGameSetting::StartBlueprintsStorage);

	M_PlayerResources[ERTSResourceType::Blueprint_Weapon].Amount = GameUpdate->GetGameSetting<int32>(
		ERTSGameSetting::StartWeaponBlueprints);
	M_PlayerResources[ERTSResourceType::Blueprint_Vehicle].Amount = GameUpdate->GetGameSetting<int32>(
		ERTSGameSetting::StartVehicleBlueprints);
}

void UPlayerResourceManager::RegisterEnergyComponent(UEnergyComp* EnergyComponent)
{
	if (not IsValid(EnergyComponent))
	{
		RTSFunctionLibrary::ReportError("UPlayer Resource Manager was supplied with an invalid energy component"
			"\n see function RegisterEnergyComponent in PlayerResourceManager.cpp.");
		return;
	}

	if (not M_EnergyComponents.Contains(EnergyComponent))
	{
		// Adjusts the supply and adds the component to the list.
		UpdateEnergySupplyWithComponent(EnergyComponent, true);
		NotifyEnergyComponentOfCurrentBaseEnergyState(EnergyComponent);
		return;
	}

	FString EnergyCompName = EnergyComponent->GetName();
	RTSFunctionLibrary::ReportError(
		"Attempted to add energy component: " + EnergyCompName +
		" to player resource manager, but it is already registered.");
}

void UPlayerResourceManager::DeregisterEnergyComponent(UEnergyComp* EnergyComponent)
{
	if (not IsValid(EnergyComponent))
	{
		RTSFunctionLibrary::ReportError("UPlayer Resource Manager was supplied with an invalid energy component"
			"\n see function DeregisterEnergyComponent in PlayerResourceManager.cpp.");
		return;
	}

	if (M_EnergyComponents.Contains(EnergyComponent))
	{
		// Adjusts the supply and removes the component from the list.
		UpdateEnergySupplyWithComponent(EnergyComponent, false);
		return;
	}

	const FString EnergyCompName = EnergyComponent->GetName();
	RTSFunctionLibrary::ReportError("Attempted to remove energy component: " + EnergyCompName +
		" from player resource manager, but it is not registered.");
}

void UPlayerResourceManager::RegisterDropOff(const TWeakObjectPtr<UResourceDropOff> DropOff, const bool bRegister)
{
	if (bRegister && not M_DropOffs.Contains(DropOff))
	{
		if (not DropOff.IsValid())
		{
			RTSFunctionLibrary::ReportError("Attempted to register invalid drop off in player resource manager."
				"\n See function RegisterDropOff in PlayerResourceManager.cpp.");
			return;
		}

		M_DropOffs.Add(DropOff);
		// Sync the resource storage with this new drop off.
		AddDropOffToPlayerResources(DropOff);
		return;
	}
	if (not bRegister && M_DropOffs.Contains(DropOff))
	{
		M_DropOffs.Remove(DropOff);
		// Remove the drop off storage and amount for each resource type supported by it on the PlayerResources.
		RemoveDropOffFromPlayerResources(DropOff);
		return;
	}
	const FString DropOffName = DropOff->GetName();
	const FString OwnerName = IsValid(DropOff->GetOwner()) ? DropOff->GetOwner()->GetName() : "Invalid";
	const FString RegisterAction = bRegister ? "Wanted to register" : "Wanted to deregister";
	RTSFunctionLibrary::ReportError(RegisterAction + " drop off: " + DropOffName +
		" in player resource manager, but it is already registered/deregistered or it is Invalid!"
		"\n Owner: " + OwnerName);
}
void UPlayerResourceManager::OnDropOffStorageChanged(const TWeakObjectPtr<UResourceDropOff> DropOff,
                                                     const ERTSResourceType Resource, const int32 StorageDelta,
                                                     const int32 ResourcesLost)
{
	if (not M_DropOffs.Contains(DropOff))
	{
		return;
	}
	FRTSResourceStorage* ResourceStorage = M_PlayerResources.Find(Resource);
	if (not ResourceStorage)
	{
		RTSFunctionLibrary::ReportError("A registered drop off changed storage for a resource the player does not have."
			"\n Resource: " + Global_GetResourceTypeAsString(Resource) +
			"\n At function UPlayerResourceManager::OnDropOffStorageChanged");
		return;
	}
	ResourceStorage->Storage += StorageDelta;
	ResourceStorage->Amount = FMath::Max(0, ResourceStorage->Amount - ResourcesLost);
}

void UPlayerResourceManager::NotifyEnergyComponentOfCurrentBaseEnergyState(UEnergyComp* EnergyComponent) const
{
	if (not IsValid(EnergyComponent))
	{
		return;
	}
	constexpr bool bIsFistTimeNotifyingSoSuppressErrors = true;
	if (M_EnergyStateChangeTracker.bIsBaseLowEnergy)
	{
		
		EnergyComponent->OnBaseEnergyChange(true, bIsFistTimeNotifyingSoSuppressErrors);
	}
}
void UPlayerResourceManager::UpdateEnergySupplyForUpgradedComponent(UEnergyComp* EnergyCompUpgraded,
                                                                    const int32 OldEnergyAmount)
{
	if (not IsValid(EnergyCompUpgraded))
	{
		return;
	}

	if (M_EnergyComponents.Contains(EnergyCompUpgraded))
	{
		M_EnergySupply -= OldEnergyAmount;
		M_EnergySupply += EnergyCompUpgraded->GetEnergySupplied();
		HandleEnergySupplyChanged();
		return;
	}

	RTSFunctionLibrary::ReportError(
		"Attempted to update energy supply for upgraded component: " + EnergyCompUpgraded->GetName() +
		" in player resource manager, but it is not registered.");
}


void UPlayerResourceManager::BeginPlay()
{
	Super::BeginPlay();
	GetIsValidPlayerController();
	BeginPlay_InitResourceFullCheckTimerManager();
}

void UPlayerResourceManager::UpdateEnergySupplyWithComponent(UEnergyComp* EnergyComponent, const bool bRegister)
{
	if (not IsValid(EnergyComponent))
	{
		return;
	}
	const int32 EnergySupplied = EnergyComponent->GetEnergySupplied();
	if (bRegister)
	{
		if (EnergySupplied < 0)
		{
			M_EnergyDemand -= EnergySupplied;
		}
		else
		{
			M_EnergySupply += EnergySupplied;
		}
		M_EnergyComponents.Add(EnergyComponent);
	}
	else
	{
		if (EnergySupplied < 0)
		{
			M_EnergyDemand += EnergySupplied;
		}
		else
		{
			M_EnergySupply -= EnergySupplied;
		}
		M_EnergyComponents.Remove(EnergyComponent);
	}
	HandleEnergySupplyChanged();
}

void UPlayerResourceManager::HandleEnergySupplyChanged()
{
	const bool bIsLowPower = M_EnergySupply < M_EnergyDemand;
	if (bIsLowPower == M_EnergyStateChangeTracker.bIsBaseLowEnergy
		&& not M_EnergyStateChangeTracker.bHasPendingEnergyState)
	{
		return;
	}

	QueueBaseEnergyStateChange(bIsLowPower);
}

void UPlayerResourceManager::QueueBaseEnergyStateChange(const bool bIsLowPower)
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	M_EnergyStateChangeTracker.bPendingLowEnergyState = bIsLowPower;
	M_EnergyStateChangeTracker.bHasPendingEnergyState = true;
	M_EnergyStateChangeTracker.M_LastEnergyStateChangeSeconds = World->GetTimeSeconds();

	if (World->GetTimerManager().IsTimerActive(M_EnergyStateChangeTracker.EnergyStateChangeTimer))
	{
		return;
	}

	World->GetTimerManager().SetTimer(
		M_EnergyStateChangeTracker.EnergyStateChangeTimer,
		this,
		&UPlayerResourceManager::ProcessPendingBaseEnergyStateChange,
		PlayerResourceEnergyConstants::MinEnergyStateChangeIntervalSeconds,
		false);
}

void UPlayerResourceManager::ProcessPendingBaseEnergyStateChange()
{
	if (not M_EnergyStateChangeTracker.bHasPendingEnergyState)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	const float TimeSinceLastChange = Now - M_EnergyStateChangeTracker.M_LastEnergyStateChangeSeconds;

	if (TimeSinceLastChange < PlayerResourceEnergyConstants::EnergyStateChangeCoalesceSeconds)
	{
		const float DelaySeconds = PlayerResourceEnergyConstants::EnergyStateChangeCoalesceSeconds - TimeSinceLastChange;
		World->GetTimerManager().SetTimer(
			M_EnergyStateChangeTracker.EnergyStateChangeTimer,
			this,
			&UPlayerResourceManager::ProcessPendingBaseEnergyStateChange,
			DelaySeconds,
			false);
		return;
	}

	ApplyBaseEnergyStateChange(M_EnergyStateChangeTracker.bPendingLowEnergyState);
	M_EnergyStateChangeTracker.bHasPendingEnergyState = false;
}

void UPlayerResourceManager::ApplyBaseEnergyStateChange(const bool bIsLowPower)
{
	if (bIsLowPower == M_EnergyStateChangeTracker.bIsBaseLowEnergy)
	{
		return;
	}

	M_EnergyStateChangeTracker.bIsBaseLowEnergy = bIsLowPower;
	NotifyEnergyComponentsBaseEnergyChange(bIsLowPower);
	PlayBaseEnergyAnnouncerVoiceLine(bIsLowPower);
}

void UPlayerResourceManager::NotifyEnergyComponentsBaseEnergyChange(const bool bIsLowPower)
{
	for (UEnergyComp* EnergyComponent : M_EnergyComponents)
	{
		if (not IsValid(EnergyComponent))
		{
			continue;
		}

		EnergyComponent->OnBaseEnergyChange(bIsLowPower, false);
	}
}

void UPlayerResourceManager::PlayBaseEnergyAnnouncerVoiceLine(const bool bIsLowPower)
{
	if (not GetIsValidPlayerController())
	{
		return;
	}

	const EAnnouncerVoiceLineType VoiceLineType = bIsLowPower
		? EAnnouncerVoiceLineType::LowBaseEnergy
		: EAnnouncerVoiceLineType::BaseEnergyRestored;

	if (FRTSNetRole::GetIsNetworkedMatch(GetWorld()) && not RTSNoticeRouting::RouteAnnouncer(*this, uint8(VoiceLineType)))
	{
		return;
	}
	M_PlayerController->PlayAnnouncerVoiceLine(VoiceLineType, true, true);
}

bool UPlayerResourceManager::GetIsValidPlayerController()
{
	if (IsValid(M_PlayerController))
	{
		return true;
	}
	M_PlayerController = FRTS_Statics::GetRTSController(this);
	return IsValid(M_PlayerController);
}

bool UPlayerResourceManager::GetIsValidHQDropOff() const
{
	if (not M_HQDropOff.IsValid())
	{
		RTSFunctionLibrary::ReportError("Player HQ DropOff reference is not valid for UPlayerResourceManager!");
		return false;
	}

	return true;
}

void UPlayerResourceManager::AddDropOffToPlayerResources(const TWeakObjectPtr<UResourceDropOff> DropOff)
{
	if (not DropOff.IsValid())
	{
		RTSFunctionLibrary::ReportError("Attempted to sync player resources with invalid drop off."
			"\n See function SyncPlayerResourcesWithNewDropOff in PlayerResourceManager.cpp.");
		return;
	}
	for (auto ResourceHarvesterCargSlot : DropOff->GetResourceDropOffCapacity())
	{
		// Add the max capacity this drop off has for the resource to the player resources.
		M_PlayerResources[ResourceHarvesterCargSlot.Key].Storage += ResourceHarvesterCargSlot.Value.MaxCapacity;
	}
}

void UPlayerResourceManager::RemoveDropOffFromPlayerResources(const TWeakObjectPtr<UResourceDropOff> DropOff)
{
	if (DropOff.IsStale(false, false))
	{
		RTSFunctionLibrary::ReportError("Attempted to sync player resources with STALE PTR to DropOff."
			"\n See function SyncPlayerResourcesWithNewDropOff in PlayerResourceManager.cpp.");
		return;
	}
	for (auto ResourceHarvesterCargoSlot : DropOff->GetResourceDropOffCapacity())
	{
		const int32 DropOffCapacity = ResourceHarvesterCargoSlot.Value.MaxCapacity;
		M_PlayerResources[ResourceHarvesterCargoSlot.Key].Storage -= DropOffCapacity;
		// Remove the resources that were stored in the drop off.
		M_PlayerResources[ResourceHarvesterCargoSlot.Key].Amount -= ResourceHarvesterCargoSlot.Value.CurrentAmount;
	}
}

void UPlayerResourceManager::UpdateDropOffsWithAddedResource(const ERTSResourceType Resource, const int32 Amount)
{
	int32 AmountLeft = Amount;
	for (auto EachDropOff : M_DropOffs)
	{
		if (not EachDropOff.IsValid())
		{
			continue;
		}
		const int32 DropOffCapacity = EachDropOff->GetDropOffCapacity(Resource);
		if (DropOffCapacity > 0)
		{
			// Fill drop off maximally.
			if (DropOffCapacity >= AmountLeft)
			{
				EachDropOff->AddResourcesNotHarvested(Resource, AmountLeft);
				return;
			}
			// Fill drop off partially.
			EachDropOff->AddResourcesNotHarvested(Resource, DropOffCapacity);
			AmountLeft -= DropOffCapacity;
			if (AmountLeft <= 0)
			{
				return;
			}
		}
	}
}

void UPlayerResourceManager::UpdateDropOffsWithSubtractedResource(const ERTSResourceType Resource, const int32 Amount)
{
	int32 AmountLeft = Amount;
	for (auto EachDropOff : M_DropOffs)
	{
		if (not EachDropOff.IsValid())
		{
			continue;
		}
		const int32 AmountInDropOff = EachDropOff->GetDropOffAmountStored(Resource);
		if (AmountInDropOff > 0)
		{
			// Check if this drop off has enough to remove the total amount left.
			if (AmountInDropOff >= AmountLeft)
			{
				EachDropOff->RemoveResources(Resource, AmountLeft);
				return;
			}
			// The drop off has less than the total amount left, empty the drop off.
			EachDropOff->RemoveResources(Resource, AmountInDropOff);
			AmountLeft -= AmountInDropOff;
			if (AmountLeft <= 0)
			{
				return;
			}
		}
	}
}

void UPlayerResourceManager::AddResourceCardsToHQ(const TArray<TPair<ERTSResourceType, int32>>& ResourceCardBonuses)
{
	if (not GetIsValidHQDropOff())
	{
		RTSFunctionLibrary::ReportError("Cannot setup resource cards on HQ DropOff as it is invalid in the"
			"Player Resource Manager!");
		return;
	}
	const TArray<ERTSResourceType> SupportedResourcesByHQ = M_HQDropOff->GetResourcesSupported();
	// Go through the provided cards that contain the resources to add to the HQ.
	for (auto EachBonusOfACard : ResourceCardBonuses)
	{
		if (not M_PlayerResources.Contains(EachBonusOfACard.Key) || not SupportedResourcesByHQ.Contains(
			EachBonusOfACard.Key))
		{
			FString ResourceName = Global_GetResourceTypeAsString(EachBonusOfACard.Key);
			RTSFunctionLibrary::ReportError(
				"A Resource card from the player profile provided a resource that is not supported"
				"by the HQ or the PlayerResourceManager!"
				"\n Resource: " + ResourceName);
			continue;
		}
		// Add the storage and value to the PlayerResources.
		M_PlayerResources[EachBonusOfACard.Key].Storage += EachBonusOfACard.Value;
		M_PlayerResources[EachBonusOfACard.Key].Amount += EachBonusOfACard.Value;
		// Update the capacity of the drop off and add the amount of the resource card as well.
		M_HQDropOff->UpgradeDropOffCapacity(EachBonusOfACard.Key, EachBonusOfACard.Value, true);
	}
}

bool UPlayerResourceManager::IsResourceTypeToBeStoredInHQ(const ERTSResourceType ResourceType) const
{
	if (const auto GameState = FRTS_Statics::GetGameState(this))
	{
		const auto HQData = GameState->GetNomadicDataOfPlayer(1, ENomadicSubtype::Nomadic_GerHq);
		return HQData.ResourceDropOffCapacity.Contains(ResourceType);
	}
	RTSFunctionLibrary::ReportError(
		"Cannot determine whether resource is to be stored in HQ at ISresourceTypeToBeStoredInHQ"
		"Due to invalid game state.");
	return false;
}

void UPlayerResourceManager::ApplyCardResourcesInstantly(const TPair<ERTSResourceType, int32>& ResourceBonusPair)
{
	if (not M_PlayerResources.Contains(ResourceBonusPair.Key))
	{
		const FString ResourceName = Global_GetResourceTypeAsString(ResourceBonusPair.Key);
		RTSFunctionLibrary::ReportError(
			"Attempted to instantly add a resource bonuse loaded from a card of the player profile"
			"but the resource bonus type is not supported by the player resources!!"
			"resource : " + ResourceName);
		return;
	}
	// Add the storage and value of this bonus.
	M_PlayerResources[ResourceBonusPair.Key].Storage += ResourceBonusPair.Value;
	M_PlayerResources[ResourceBonusPair.Key].Amount += ResourceBonusPair.Value;
}

void UPlayerResourceManager::ReportInvalidDataError(const FTrainingOption& TrainingOption) const
{
	const FString UnitType = Global_GetUnitTypeString(TrainingOption.UnitType);
	const FString SubType = FString::FromInt(TrainingOption.SubtypeValue);
	const FString ErrorMessage = "Invalid data for training option: " + UnitType + " " + SubType +
		"\n See function ReportInvalidDataError in PlayerResourceManager.cpp.";
	RTSFunctionLibrary::ReportError(ErrorMessage);
}
