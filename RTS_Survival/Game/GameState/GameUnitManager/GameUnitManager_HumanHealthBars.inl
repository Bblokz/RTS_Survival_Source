void UGameUnitManager::ApplyPlayerTankHealthBarVisibilityStrategy(const ERTSPlayerHealthBarVisibilityStrategy Strategy)
{
	RTSPlayerOneUI::ForEachHuman(FRTSPlayers::CaptureRoles(), [this, Strategy](const uint8 Player)
	{
		GameUnitManagerHealthBarVisibility::ApplyPlayerStrategyToActors(
			GetUnitsOfPlayer(Player).TankMasters, Strategy);
	});
}

void UGameUnitManager::ApplyPlayerSquadHealthBarVisibilityStrategy(const ERTSPlayerHealthBarVisibilityStrategy Strategy)
{
	const TSet<ASquadController*> SquadControllers = GatherSquadControllersOfAllPlayers();

	for (ASquadController* SquadController : SquadControllers)
	{
		URTSComponent* RTSComponent = nullptr;
		UHealthComponent* HealthComponent = nullptr;
		if (not GameUnitManagerDetailedState::TryGetActorComponents(SquadController, RTSComponent, HealthComponent))
		{
			continue;
		}

		if (not FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer()))
		{
			continue;
		}

		HealthComponent->OnOverwiteHealthbarVisiblityPlayer(Strategy);
	}
}

void UGameUnitManager::ApplyPlayerNomadicHealthBarVisibilityStrategy(
	const ERTSPlayerHealthBarVisibilityStrategy Strategy)
{
	RTSPlayerOneUI::ForEachHuman(FRTSPlayers::CaptureRoles(), [this, Strategy](const uint8 Player)
	{
		GameUnitManagerHealthBarVisibility::ApplyPlayerStrategyToNomadicActors(
			GetUnitsOfPlayer(Player).Actors, Strategy);
	});
}

void UGameUnitManager::ApplyPlayerBxpHealthBarVisibilityStrategy(const ERTSPlayerHealthBarVisibilityStrategy Strategy)
{
	RTSPlayerOneUI::ForEachHuman(FRTSPlayers::CaptureRoles(), [this, Strategy](const uint8 Player)
	{
		GameUnitManagerHealthBarVisibility::ApplyPlayerStrategyToActors(
			GetUnitsOfPlayer(Player).Bxps, Strategy);
	});
}

void UGameUnitManager::ApplyPlayerAircraftHealthBarVisibilityStrategy(
	const ERTSPlayerHealthBarVisibilityStrategy Strategy)
{
	RTSPlayerOneUI::ForEachHuman(FRTSPlayers::CaptureRoles(), [this, Strategy](const uint8 Player)
	{
		GameUnitManagerHealthBarVisibility::ApplyPlayerStrategyToActors(
			GetUnitsOfPlayer(Player).AircraftMasters, Strategy);
	});
}
