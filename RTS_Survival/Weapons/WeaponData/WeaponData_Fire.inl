void UWeaponState::Fire(const FVector& AimPointOpt /*= nullptr*/)
{
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (FRTSNetRole::BlockClientFire(World))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(World);
		if (FRTSNetSmokeFight::CeaseFire())
		{
			return;
		}
#endif
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(FireWeapon);
	if ((FRTSPlayers::HasMatchRoles() && OwningPlayer == INDEX_NONE)
		|| GetHasModuleRestriction(M_ModuleFireRestrictionSources))
	{
		return;
	}
	if (IsValid(WeaponOwner.GetObject()) && FireModeFunc)
	{
		OnFireRequested();
		ExplicitAimPoint = AimPointOpt;
		// Fires the weapon based on the EWeaponFireMode.
		(this->*FireModeFunc)();
	}
}
