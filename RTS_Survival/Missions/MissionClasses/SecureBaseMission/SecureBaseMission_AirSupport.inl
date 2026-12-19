void USecureBaseMission::LaunchAirSupport()
{
	if (bM_HasAirSupportLaunched)
	{
		return;
	}
	const URTSGlobalAbilitySettings* const Settings = GetDefault<URTSGlobalAbilitySettings>();
	UGlobalAbilitySetDataAsset* const AbilitySet = IsValid(Settings)
		                                               ? Settings->GlobalAbilityDataAsset.LoadSynchronous()
		                                               : nullptr;
	ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	const int32 Recipient = EnemyMissionPlayers::SupportOwner(M_AssaultPlayer, FRTSPlayers::CaptureRoles());
	UGlobalAbilitiesManager* const Manager = Recipient == FRTSMatchSlots::Guest
		? EnemyMissionPlayers::GuestAbilities(this) : IsValid(PlayerController)
		                                         ? PlayerController->GetGlobalAbilitiesManager()
		                                         : nullptr;
	UGlobalAbility* const Ability = IsValid(AbilitySet)
		                                ? AbilitySet->GetGLobalAbilityForTypeAsCopyFromTemplate(
			                                AssaultResponse.AirSupportAbility).Get()
		                                : nullptr;
	if (not IsValid(Ability) || not IsValid(Manager))
	{
		RTSFunctionLibrary::ReportError("Secure base mission " + GetName() + ": no air support; ability "
			+ UEnum::GetValueAsString(AssaultResponse.AirSupportAbility) + " is not in the global ability data asset "
			"or the player has no global abilities manager.");
		return;
	}
	if (UGA_AircraftStrafing* const Strafing = Cast<UGA_AircraftStrafing>(Ability))
	{
		Strafing->SetMissionStrafeOverrides(AssaultResponse.AirSupportAircraftCount,
		                                    AssaultResponse.AirSupportStrafeSeconds,
		                                    AssaultResponse.bAirSupportStaysOnTarget);
	}
	bM_HasAirSupportLaunched = true;
	M_AirSupportAbility = Ability;
	Ability->InitGlobalAbility(Recipient, Manager, PlayerController);
	Ability->ExecuteAbilityAtLocation(AssaultResponse.AirSupportTarget);
	ScheduleFollowUpsAfterAirSupport();
}
