TMap<ERTSResourceType, int32> FRTS_Statics::GetResourceCostsOfTrainingOption(
	const FTrainingOption& TrainingOption,
	bool& bIsValidCosts,
	const UObject* WorldContextObject)
{
	int32 Owner = RTSPlayers::HumanPlayer;
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto* Wallet = Cast<UPlayerResourceManager>(WorldContextObject);
		Owner = Wallet ? Wallet->EconomicOwner() : FRTSPlayerStates::GetLocalPlayer(WorldContextObject);
	}
	bIsValidCosts = true;
	switch (TrainingOption.UnitType)
	{
	case EAllUnitType::UNType_None:
		{
			bIsValidCosts = false;
			return {};
		}
	case EAllUnitType::UNType_Squad:
		{
			const ESquadSubtype SquadType = static_cast<ESquadSubtype>(TrainingOption.SubtypeValue);
			TMap<ERTSResourceType, int32> SquadCosts = FRTS_Statics::BP_GetSquadDataOfPlayer(
				Owner, SquadType, WorldContextObject, bIsValidCosts).Cost.ResourceCosts;
			UnitVariantPrices::ApplyEquipped(WorldContextObject, Owner, TrainingOption, SquadCosts);
			return SquadCosts;
		}
	case EAllUnitType::UNType_Harvester:
		{
			bIsValidCosts = false;
			return {};
		}
	case EAllUnitType::UNType_Tank:
		{
			const ETankSubtype TankType = static_cast<ETankSubtype>(TrainingOption.SubtypeValue);
			TMap<ERTSResourceType, int32> TankCosts = FRTS_Statics::BP_GetTankDataOfPlayer(
				Owner, TankType, WorldContextObject, bIsValidCosts).Cost.ResourceCosts;
			UnitVariantPrices::ApplyEquipped(WorldContextObject, Owner, TrainingOption, TankCosts);
			return TankCosts;
		}
	case EAllUnitType::UNType_Nomadic:
		{
			const ENomadicSubtype NomadicType = static_cast<ENomadicSubtype>(TrainingOption.SubtypeValue);
			return FRTS_Statics::BP_GetNomadicDataOfPlayer(Owner, NomadicType, WorldContextObject, bIsValidCosts).Cost.
				ResourceCosts;
		}
	case EAllUnitType::UNType_BuildingExpansion:
		{
			const EBuildingExpansionType BxpType = static_cast<EBuildingExpansionType>(TrainingOption.SubtypeValue);
			TMap<ERTSResourceType, int32> ShieldRailCosts;
			if (ShieldRailDepot::TryGetCosts(BxpType, ShieldRailCosts))
			{
				return ShieldRailCosts;
			}
			if (FRTSPlayers::HasMatchRoles())
			{
				const auto* State = GetGameState(WorldContextObject);
				bIsValidCosts = IsValid(State) && FRTSPlayers::IsHumanPlayer(Owner);
				return bIsValidCosts ? State->GetBxpDataOfPlayer(Owner, BxpType, nullptr).Cost.ResourceCosts
					: TMap<ERTSResourceType, int32>();
			}
			return FRTS_Statics::BP_GetPlayerBxpData(BxpType, WorldContextObject, bIsValidCosts).Cost.ResourceCosts;
		}
	case EAllUnitType::UNType_Aircraft:
		{
			const EAircraftSubtype AircraftType = static_cast<EAircraftSubtype>(TrainingOption.SubtypeValue);
			return FRTS_Statics::BP_GetAircraftDataOfPlayer(Owner, AircraftType, WorldContextObject, bIsValidCosts).Cost.
				ResourceCosts;
		}
	case EAllUnitType::UNType_StandaloneTurret:
		bIsValidCosts = false;
		return {};
	}
	RTSFunctionLibrary::ReportError(
		"Error resource not found. \n At function GetResourceCostsOfTrainingOption in PlayerResourceManager.cpp."
		"\n Resource: " + Global_GetResourceTypeAsString(ERTSResourceType::Resource_None));
	bIsValidCosts = false;
	return {};
}
