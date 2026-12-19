void ABuildingExpansion::ApplyGlobalAbilityCooldownBonus()
{
	// Already registered (an unpacked or rebuilt expansion), or this expansion grants no bonus.
	if (M_CooldownBonusOwner != INDEX_NONE || M_GlobalAbilityCooldownMlt >= 1.f
		|| (FRTSPlayers::HasMatchRoles() && FRTSNetRole::GetIsConnectedClient(*this)))
	{
		return;
	}
	// Only the player's abilities: an enemy's cipher room speeds up nothing (as the office's discount).
	if (not GetIsValidRTSComponent() || not FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer()))
	{
		return;
	}
	const int32 BonusOwner = RTSComponent->GetOwningPlayer();
	UGlobalAbilitiesManager* GlobalAbilitiesManager = GlobalAirDelivery::Manager(this, BonusOwner);
	if (not IsValid(GlobalAbilitiesManager))
	{
		RTSFunctionLibrary::ReportError("Expansion grants a commander ability cooldown bonus but the player has no"
			" global abilities manager."
			"\n Expansion: " + GetName() +
			"\n At function ABuildingExpansion::ApplyGlobalAbilityCooldownBonus");
		return;
	}
	GlobalAbilitiesManager->RegisterCooldownMlt(this, M_GlobalAbilityCooldownMlt);
	M_CooldownBonusOwner = BonusOwner;
}

void ABuildingExpansion::RemoveGlobalAbilityCooldownBonus()
{
	if (M_CooldownBonusOwner == INDEX_NONE)
	{
		return;
	}
	const int32 BonusOwner = M_CooldownBonusOwner;
	M_CooldownBonusOwner = INDEX_NONE;
	UGlobalAbilitiesManager* GlobalAbilitiesManager = GlobalAirDelivery::Manager(this, BonusOwner);
	if (not IsValid(GlobalAbilitiesManager))
	{
		// The match is ending: the controller and its abilities go with it.
		return;
	}
	GlobalAbilitiesManager->UnregisterCooldownMlt(this);
}
