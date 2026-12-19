int32 UMissionBase::DoesPlayerHaveAnySquadsOfType(const TArray<ESquadSubtype>& SquadTypes) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError("Mission failed checking squads by type because game unit manager is invalid.");
		return 0;
	}

	return EnemyMissionPlayers::Total([&](const uint8 Player)
	{
		return GameUnitManager->GetPlayerSquadCountOfTypes(Player, SquadTypes);
	});
}

int32 UMissionBase::DoesPlayerHaveAnyTankMastersOfType(const TArray<ETankSubtype>& TankTypes) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError("Mission failed checking tanks by type because game unit manager is invalid.");
		return 0;
	}

	return EnemyMissionPlayers::Total([&](const uint8 Player)
	{
		return GameUnitManager->GetPlayerTankCountOfTypes(Player, TankTypes);
	});
}

int32 UMissionBase::DoesPlayerHaveAnyBuildingExpansionsOfType(
	const TArray<EBuildingExpansionType>& BuildingExpansionTypes) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError(
			"Mission failed checking building expansions by type because game unit manager is invalid.");
		return 0;
	}

	return EnemyMissionPlayers::Total([&](const uint8 Player)
	{
		return GameUnitManager->GetPlayerBxpTotalCountOfTypes(Player, BuildingExpansionTypes);
	});
}

int32 UMissionBase::DoesPlayerHaveAnyAircraftMastersOfType(const TArray<EAircraftSubtype>& AircraftTypes) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError(
			"Mission failed checking aircraft by type because game unit manager is invalid.");
		return 0;
	}

	return EnemyMissionPlayers::Total([&](const uint8 Player)
	{
		return GameUnitManager->GetPlayerAircraftCountOfTypes(Player, AircraftTypes);
	});
}
