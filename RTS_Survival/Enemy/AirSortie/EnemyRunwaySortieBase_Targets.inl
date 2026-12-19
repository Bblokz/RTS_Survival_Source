AActor* AEnemyRunwaySortieBase::FindPlayerHQ() const
{
	if (FRTSPlayers::HasMatchRoles())
	{
		return EnemyMissionPlayers::TargetHQ(this, GetEnemyPlayer(), EnemyMissionPlayers::Preferred(FMath::RandBool()));
	}
	const ACPPController* PlayerController = FRTS_Statics::GetRTSController(this);
	ANomadicVehicle* HQ = IsValid(PlayerController) ? PlayerController->GetPlayerHq() : nullptr;
	return RTSFunctionLibrary::RTSIsValid(HQ) ? HQ : nullptr;
}

AActor* AEnemyRunwaySortieBase::FindRandomPlayerUnit() const
{
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(UnitManager))
	{
		return nullptr;
	}
	TArray<AActor*> Candidates;
	for (ASquadUnit* SquadUnit : FRTSPlayers::HasMatchRoles()
		? UnitManager->GetSquadUnitsOfPlayers(FRTSPlayers::GetActiveHostileMask(GetEnemyPlayer()))
		: UnitManager->GetSquadUnitsOfPlayer(RTSPlayers::HumanPlayer))
	{
		if (RTSFunctionLibrary::RTSIsValid(SquadUnit))
		{
			Candidates.Add(SquadUnit);
		}
	}
	for (ATankMaster* Tank : FRTSPlayers::HasMatchRoles()
		? UnitManager->GetTanksOfPlayers(FRTSPlayers::GetActiveHostileMask(GetEnemyPlayer()))
		: UnitManager->GetPlayerTanks(RTSPlayers::HumanPlayer))
	{
		if (RTSFunctionLibrary::RTSIsValid(Tank))
		{
			Candidates.Add(Tank);
		}
	}
	if (Candidates.IsEmpty())
	{
		return nullptr;
	}
	return Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
}
