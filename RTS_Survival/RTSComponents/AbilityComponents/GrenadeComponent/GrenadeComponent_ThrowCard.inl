void UGrenadeComponent::SetAbilityToThrowGrenade()
{
	if (not GetIsValidSquadController())
	{
		return;
	}

	// Whichever grenade button the card shows is replaced by a fresh entry, which also clears the cooldown the
	// throw order put on the card when it started.
	const FUnitAbilityEntry GrenadeAbilityEntry = CreateGrenadeAbilityEntry(EAbilityID::IdThrowGrenade);
	const EAbilityID GrenadeButtons[] = {
		EAbilityID::IdGrenadesResupplying, EAbilityID::IdCancelThrowGrenade, EAbilityID::IdThrowGrenade
	};
	for (const EAbilityID GrenadeButton : GrenadeButtons)
	{
		if (M_SquadController->SwapAbility(GrenadeButton, GrenadeAbilityEntry.CustomType, GrenadeAbilityEntry))
		{
			return;
		}
	}
	int32 PreferredSlot = M_Settings.PreferredIndex;
	if (FRTSPlayers::HasMatchRoles() && PreferredSlot >= 0)
	{
		const auto* const Data = M_SquadController->GetIsValidCommandData();
		if (not IsValid(Data))
		{
			return;
		}
		if (not Data->GetIsCardSlotAvailableForGenericAbility(PreferredSlot))
		{
			PreferredSlot = INDEX_NONE;
		}
	}
	M_SquadController->AddAbility(GrenadeAbilityEntry, PreferredSlot);
}
