int32 UPlayerResourceManager::MatchEconomicOwner() const
{
	if (this == FRTSPlayerStates::GetResourceManagerOfPlayer(this, FRTSMatchSlots::Guest))
	{
		return FRTSMatchSlots::Guest;
	}
	return this == FRTSPlayerStates::GetResourceManagerOfPlayer(this, FRTSMatchSlots::Host)
		? FRTSMatchSlots::Host : INDEX_NONE;
}

bool UPlayerResourceManager::IsPassiveInMatch() const
{
	return FRTSPlayers::HasMatchRoles() && (FRTSControllerBinding::ReadOnly(this)
		|| not FRTSPlayers::IsHumanPlayer(EconomicOwner()));
}

void UPlayerResourceManager::CheatAddStorage(const ERTSResourceType Resource, const int32 Amount)
{
	if (IsPassive() || (FRTSPlayers::HasMatchRoles() && Amount < 0))
	{
		return;
	}
	if (M_PlayerResources.Contains(Resource))
	{
		M_PlayerResources[Resource].Storage += Amount;
		M_PlayerResources[Resource].Amount += Amount;
	}
}

void UPlayerResourceManager::AddCustomResourceBonuses(
	const TArray<TPair<ERTSResourceType, int32>>& CustomResourceCardBonuses)
{
	if (IsPassive())
	{
		return;
	}
	for (auto EachBonus : CustomResourceCardBonuses)
	{
		M_HqResourceBonusesAwaitingHqSpawn.Add(EachBonus);
	}
}

void UPlayerResourceManager::FillHQDropOffToCapacity()
{
	if (IsPassive())
	{
		return;
	}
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
	if (FRTSPlayers::HasMatchRoles() ? not FRTSPlayers::IsHumanPlayer(EconomicOwner()) : not GetIsValidPlayerController())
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
	if (not FRTSPlayers::HasMatchRoles() || GetIsValidPlayerController())
	{
		M_PlayerController->DisplayErrorMessage(Error);
	}
	return false;
}

bool UPlayerResourceManager::GetCanPayForBxp(const EBuildingExpansionType BxpType)
{
	if (FRTSPlayers::HasMatchRoles() ? not FRTSPlayers::IsHumanPlayer(EconomicOwner()) : not GetIsValidPlayerController())
	{
		return false;
	}
	const auto* State = FRTSPlayers::HasMatchRoles() ? FRTS_Statics::GetGameState(this) : nullptr;
	if (FRTSPlayers::HasMatchRoles() && not IsValid(State))
	{
		return false;
	}
	const FBxpData BxpData = IsValid(State) ? State->GetBxpDataOfPlayer(EconomicOwner(), BxpType, nullptr)
		: URTSBlueprintFunctionLibrary::BP_GetPlayerBxpData(BxpType, this);
	const EPlayerError Error = GetCanPayForCost(BxpData.Cost.ResourceCosts);
	if (Error == EPlayerError::Error_None)
	{
		return true;
	}
	if (not FRTSPlayers::HasMatchRoles() || GetIsValidPlayerController())
	{
		M_PlayerController->DisplayErrorMessage(Error);
	}
	return false;
}

void UPlayerResourceManager::RefundBxp(const EBuildingExpansionType BxpType)
{
	if (IsPassive())
	{
		return;
	}
	if (FRTSPlayers::HasMatchRoles() ? not FRTSPlayers::IsHumanPlayer(EconomicOwner()) : not GetIsValidPlayerController())
	{
		return;
	}
	const auto* State = FRTSPlayers::HasMatchRoles() ? FRTS_Statics::GetGameState(this) : nullptr;
	if (FRTSPlayers::HasMatchRoles() && not IsValid(State))
	{
		return;
	}
	const FBxpData BxpData = IsValid(State) ? State->GetBxpDataOfPlayer(EconomicOwner(), BxpType, nullptr)
		: URTSBlueprintFunctionLibrary::BP_GetPlayerBxpData(BxpType, this);
	(void)RefundCosts(BxpData.Cost.ResourceCosts);
}

bool UPlayerResourceManager::PayForBxp(const EBuildingExpansionType BxpType)
{
	if (IsPassive())
	{
		return false;
	}
	if (FRTSPlayers::HasMatchRoles() ? not FRTSPlayers::IsHumanPlayer(EconomicOwner()) : not GetIsValidPlayerController())
	{
		return false;
	}

	const auto* State = FRTSPlayers::HasMatchRoles() ? FRTS_Statics::GetGameState(this) : nullptr;
	if (FRTSPlayers::HasMatchRoles() && not IsValid(State))
	{
		return false;
	}
	const FBxpData BxpData = IsValid(State) ? State->GetBxpDataOfPlayer(EconomicOwner(), BxpType, nullptr)
		: URTSBlueprintFunctionLibrary::BP_GetPlayerBxpData(BxpType, this);
	const EPlayerError Error = GetCanPayForCost(BxpData.Cost.ResourceCosts);
	if (Error != EPlayerError::Error_None)
	{
		if (not FRTSPlayers::HasMatchRoles() || GetIsValidPlayerController())
		{
			M_PlayerController->DisplayErrorMessage(Error);
		}
		return false;
	}

	return PayForCosts(BxpData.Cost.ResourceCosts);
}

bool UPlayerResourceManager::PayForCosts(const TMap<ERTSResourceType, int32>& Costs)
{
	if (IsPassive())
	{
		return false;
	}
	// Do check.
	for (const auto EachCost : Costs)
	{
		if ((FRTSPlayers::HasMatchRoles() && EachCost.Value < 0) || not GetHasEnoughOfResource(EachCost.Key, EachCost.Value))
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
	if (IsPassive())
	{
		return false;
	}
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
	if (IsPassive())
	{
		return false;
	}
	return RefundCosts(UnitCost.ResourceCosts);
}

void UPlayerResourceManager::PayForCostsNoCheck(const TMap<ERTSResourceType, int32>& Costs)
{
	if (IsPassive())
	{
		return;
	}
	for (const auto EachCost : Costs)
	{
		SubtractResource(EachCost.Key, EachCost.Value);
	}
}

bool UPlayerResourceManager::AddResource(const ERTSResourceType Resource, const int32 Amount)
{
	if (IsPassive() || (FRTSPlayers::HasMatchRoles() && Amount < 0))
	{
		return false;
	}
	if (M_PlayerResources.Contains(Resource))
	{
		// Check if the provided amount fits in storage.
		if (int64(M_PlayerResources[Resource].Amount) + Amount <= M_PlayerResources[Resource].Storage)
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
	if (IsPassive() || (FRTSPlayers::HasMatchRoles() && Amount < 0))
	{
		return;
	}
	if (M_PlayerResources.Contains(Resource))
	{
		// Check if the provided amount fits in storage.
		if (int64(M_PlayerResources[Resource].Amount) + Amount <= M_PlayerResources[Resource].Storage)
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
	if (IsPassive() || (FRTSPlayers::HasMatchRoles() && Amount < 0))
	{
		return;
	}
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
	if (IsPassive())
	{
		return;
	}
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

void UPlayerResourceManager::InitializeResourcesSettings(URTSGameSettingsHandler* GameUpdate)
{
	if (IsPassive())
	{
		return;
	}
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
	if (IsPassive())
	{
		return;
	}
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
	if (IsPassive())
	{
		return;
	}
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
	if (IsPassive())
	{
		return;
	}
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
	// A destroyed drop off deregisters while it is being cleaned up; the weak pointer is already empty then.
	const UResourceDropOff* const ReportedDropOff = DropOff.Get();
	const FString DropOffName = GetNameSafe(ReportedDropOff);
	const FString OwnerName = ReportedDropOff ? GetNameSafe(ReportedDropOff->GetOwner()) : TEXT("Invalid");
	const FString RegisterAction = bRegister ? "Wanted to register" : "Wanted to deregister";
	RTSFunctionLibrary::ReportError(RegisterAction + " drop off: " + DropOffName +
		" in player resource manager, but it is already registered/deregistered or it is Invalid!"
		"\n Owner: " + OwnerName);
}

void UPlayerResourceManager::OnDropOffStorageChanged(const TWeakObjectPtr<UResourceDropOff> DropOff,
                                                     const ERTSResourceType Resource, const int32 StorageDelta,
                                                     const int32 ResourcesLost)
{
	if (IsPassive())
	{
		return;
	}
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

void UPlayerResourceManager::UpdateEnergySupplyForUpgradedComponent(UEnergyComp* EnergyCompUpgraded,
                                                                    const int32 OldEnergyAmount)
{
	if (IsPassive())
	{
		return;
	}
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
	if (IsPassive())
	{
		return;
	}
	GetIsValidPlayerController();
	BeginPlay_InitResourceFullCheckTimerManager();
}

bool UPlayerResourceManager::GetIsValidPlayerController()
{
	if (FRTSPlayers::HasMatchRoles())
	{
		if (Cast<ARTSSeatAuthority>(GetOwner()))
		{
			return false;
		}
		M_PlayerController = FRTSPlayerStates::GetControllerOfPlayer(this, EconomicOwner());
		return IsValid(M_PlayerController);
	}
	if (IsValid(M_PlayerController))
	{
		return true;
	}
	M_PlayerController = FRTS_Statics::GetRTSController(this);
	return IsValid(M_PlayerController);
}
