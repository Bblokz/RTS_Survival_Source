ATankMaster* URTSBlueprintFunctionLibrary::GetPlayerCommandVehicle(const UObject* WorldContextObject)
{
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(WorldContextObject);
	if (not IsValid(UnitManager))
	{
		return nullptr;
	}
	if (not FRTSPlayers::HasMatchRoles())
	{
		return UnitManager->GetPlayerCommandVehicle();
	}
	const int32 Viewer = FRTSPlayerStates::GetLocalPlayer(WorldContextObject);
	return FRTSPlayers::IsHumanPlayer(Viewer) ? UnitManager->GetCommandVehicleForPlayer(uint8(Viewer)) : nullptr;
}

ANomadicVehicle* URTSBlueprintFunctionLibrary::GetPlayerHQ(const UObject* WorldContextObject)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const uint8 Viewer = static_cast<uint8>(FRTSPlayerStates::GetLocalPlayer(WorldContextObject));
		return FRTSControllerBinding::Headquarters(WorldContextObject, Viewer);
	}
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(WorldContextObject);
	if (not IsValid(UnitManager))
	{
		return nullptr;
	}
	return UnitManager->GetPlayerHQ();
}
