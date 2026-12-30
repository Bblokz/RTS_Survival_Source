// Copyright (C) Bas Blokzijl - All rights reserved.

bool UHealthComponent::TakeDamage(float& InOutDamage, const ERTSDamageType DamageType)
{
	// A client deals no damage and decides no death: health and deaths come from the host. Answered as an
	// invulnerable unit answers.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		InOutDamage = 0.f;
		return false;
	}
	if (bIsInvulnerable)
	{
		InOutDamage = 0.f;
		return false;
	}
	// Apply reductions
	InOutDamage *= DamageReductionSettings.DamageReductionMlt;
	InOutDamage -= DamageReductionSettings.DamageReduction;

	if (InOutDamage <= 0.f)
	{
		InOutDamage = 0.f;
		return false;
	}

	const bool bIsFireDamage = DamageType == ERTSDamageType::Fire;
	if (bIsFireDamage && CanTolerateFireDamage(InOutDamage))
	{
		// Fire did not reach threshold to cause health damage.
		InOutDamage = 0.f;
		OnUnitInCombat();
		return false;
	}

	const float PreviousHealth = CurrentHealth;
	const float AppliedDamage = FMath::Min(InOutDamage, PreviousHealth);

	CurrentHealth = FMath::Clamp(PreviousHealth - AppliedDamage, 0.f, MaxHealth);
	InOutDamage = AppliedDamage;
	if (M_OnHealthLost.IsBound() && CurrentHealth < PreviousHealth)
	{
		M_OnHealthLost.Broadcast();
	}

#if RTS_WITH_MAP_TESTS
	if (CurrentHealth < PreviousHealth && GetWorld() && GetWorld()->GetNetMode() == NM_Client)
	{
		FRTSNetSmokeFight::Counter(TEXT("damage_applied"), 1);
	}
	// Map tests (four-player skirmish) count who really hurt whom here: the one place every loss of health passes.
	if (FDamageMapTestHooks::GetHasListeners())
	{
		FDamageMapTestHooks::ReportDamageApplied(GetOwner(), AppliedDamage, CurrentHealth <= 0.f);
	}
#endif

	OnUnitInCombat();
	UpdateHealthBar();
	return CurrentHealth <= 0.f;
}
