void UGlobalAbilitiesManager::InitGlobalAbilitiesManager(const int32 OwningPlayer,
                                                         const TArray<EGlobalAbility>& GlobalAbilities,
                                                         UW_GlobalAbilityPanel* W_GlobalAbilityPanel,
                                                         TObjectPtr<UPlayerResourceManager> PlayerResourceMgr,
                                                         TObjectPtr<UGameUnitManager> GameUnitMgr,
                                                         TObjectPtr<UPlayerTechManager> PlayerTechMgr,
                                                         const FVector& PlayerStartLocation,
                                                         const float AircraftHeight)
{
	M_OwningPlayer = OwningPlayer;
	// Player and enemy ability managers both need unit requirement checks.
	M_GameUnitManager = GameUnitMgr;
	if (IsPlayerAbilityManager())
	{
		M_GlobalAbilityPanel = W_GlobalAbilityPanel;
		if ((not FRTSPlayers::HasMatchRoles() || M_GlobalAbilityPanel.Get()) && EnsureIsValidGlobalAbilityPanel())
		{
			M_GA_Description = M_GlobalAbilityPanel.Get()->GetDescription();
			if (EnsureIsValidGlobalAbilityDescription())
			{
				M_GA_Description.Get()->HideDescription();
			}
		}

		M_PlayerResourceManager = PlayerResourceMgr;
		M_PlayerTechManager = PlayerTechMgr;
		(void)EnsureIsValidPlayerResourceManager();
		(void)EnsureIsValidPlayerTechManager();
		(void)EnsureIsValidGameUnitManager();
	}
	LoadGlobalAbilities(GlobalAbilities);
	SetupSpawnSettings(PlayerStartLocation, AircraftHeight);
}
