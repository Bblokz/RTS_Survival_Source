// Copyright (C) Bas Blokzijl - All rights reserved.

AActor* UGameUnitManager::GetClosestTargetPreferSquadUnit(
	const uint8 PlayerSearch,
	const float SearchRadius,
	const FVector SearchLocation) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return nullptr;
	}
	using namespace GameUnitManagerClosestTarget;
	// The targets are the units of every player the searching unit fights.
	const uint8 HostileMask = FRTSPlayers::GetHostileMask(PlayerSearch);
	FClosestTargetSearch Search(SearchLocation, SearchRadius);

	// Prefer squads
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::SquadUnits);
	if (Search.Target) { return Search.Target; }

	// Then tanks
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::TankMasters);
	if (Search.Target) { return Search.Target; }

	// NEW: Finally BXPs (buildings)
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::Bxps);

	return Search.Target;
}

AActor* UGameUnitManager::GetClosestTargetPreferTank(
	const uint8 PlayerSearch,
	const float SearchRadius,
	const FVector& SearchLocation) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return nullptr;
	}
	using namespace GameUnitManagerClosestTarget;
	// The targets are the units of every player the searching unit fights.
	const uint8 HostileMask = FRTSPlayers::GetHostileMask(PlayerSearch);
	FClosestTargetSearch Search(SearchLocation, SearchRadius);

	// Prefer tanks
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::TankMasters);
	if (Search.Target) { return Search.Target; }

	// Then squads
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::SquadUnits);
	if (Search.Target) { return Search.Target; }

	// NEW: Finally BXPs (buildings)
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::Bxps);

	return Search.Target;
}

AActor* UGameUnitManager::GetClosestTarget(
	const uint8 PlayerSearch,
	const float SearchRadius,
	const FVector& SearchLocation) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return nullptr;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(FindTarget);

	using namespace GameUnitManagerClosestTarget;
	// The targets are the units of every player the searching unit fights.
	const uint8 HostileMask = FRTSPlayers::GetHostileMask(PlayerSearch);
	FClosestTargetSearch Search(SearchLocation, SearchRadius);

	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::TankMasters);
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::SquadUnits);
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::Actors);
	// NEW: BXPs too
	ConsiderUnitsOfPlayers(Search, M_UnitsOfPlayer, HostileMask, &FGameUnitsOfPlayer::Bxps);

	return Search.Target;
}
