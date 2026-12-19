void USkirmishPerceptionComponent::TryBindHumanAbilities()
{
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		return;
	}
	if (FRTSPlayers::HasMatchRoles() && not M_GuestAimHandle.IsValid())
	{
		UGlobalAbilitiesManager* const Guest = EnemyMissionPlayers::GuestAbilities(this);
		if (IsValid(Guest))
		{
			M_GuestAimManager = Guest;
			M_GuestAimHandle = Guest->OnPlayerAbilityAimed.AddUObject(this, &USkirmishPerceptionComponent::OnHumanAbilityAimed);
		}
	}
	if (M_HumanAbilityHandle.IsValid())
	{
		return;
	}
	const ACPPController* const Human = FRTS_Statics::GetRTSController(this);
	UGlobalAbilitiesManager* const Manager = IsValid(Human) ? Human->GetGlobalAbilitiesManager() : nullptr;
	if (not IsValid(Manager))
	{
		return;
	}
	M_HumanAbilityManager = Manager;
	M_HumanAbilityHandle = Manager->OnPlayerAbilityAimed.AddUObject(this, &USkirmishPerceptionComponent::OnHumanAbilityAimed);
}

void USkirmishPerceptionComponent::UnbindHumanAbilities()
{
	// The manager may be gone before this component at level teardown: nothing is left to unbind then.
	UGlobalAbilitiesManager* const Manager = M_HumanAbilityManager.Get();
	if (IsValid(Manager) && M_HumanAbilityHandle.IsValid())
	{
		Manager->OnPlayerAbilityAimed.Remove(M_HumanAbilityHandle);
	}
	M_HumanAbilityHandle.Reset();
	if (UGlobalAbilitiesManager* const Guest = M_GuestAimManager.Get())
	{
		Guest->OnPlayerAbilityAimed.Remove(M_GuestAimHandle);
	}
	M_GuestAimManager.Reset();
	M_GuestAimHandle.Reset();
	M_HumanAbilityManager.Reset();
}

void USkirmishPerceptionComponent::OnHumanAbilityAimed(UGlobalAbility* Ability, const FVector& LineStart,
	const FVector& LineEnd)
{
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Ability) || not IsValid(Controller))
	{
		return;
	}
	using namespace SkirmishPerceptionObservation;
	const bool bAirStrike = IsAirStrikeAbility(*Ability);
	const bool bBarrage = Ability->IsA<UGA_Barrage>();
	const int32 Player = Controller->GetControlledPlayer();
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(Controller);
	const int32 EvidenceOwner = FCoopEnemyPolicy::AppliesTo(this) ? FCoopEnemyPolicy::Active->EvidenceOwner()
		: FRTSPlayers::HasMatchRoles() ? EnemyMissionPlayers::EvidenceOwner(Ability->GetOwningPlayer(), FRTSPlayers::CaptureRoles())
		: RTSPlayers::HumanPlayer;
	if ((not bAirStrike && not bBarrage) || not IsValid(UnitManager)
		|| not FRTSPlayers::IsPlayerInMask(EvidenceOwner, FRTSPlayers::GetActiveHostileMask(Player)))
	{
		return;
	}
	// Only what falls on this AI is perceived: the same strike on another player's base tells this one nothing.
	FVector Nearest = LineStart;
	const float Share = GetEvidenceShare(GatherOwnAssets(*UnitManager, Player), LineStart, LineEnd, Nearest);
	if (Share <= 0.f)
	{
		return;
	}
	if (bBarrage)
	{
		++M_Counters.BarrageAbilities;
		ReportBarrage(EvidenceOwner, Nearest, M_Tuning.BarrageAbilityEvidence * Share);
		return;
	}
	++M_Counters.AirStrikeAbilities;
	M_StrikeMarkers.Add({EvidenceOwner, Nearest, GetNow()});
	ReportAirAttack(EvidenceOwner, Nearest, M_Tuning.AirStrikeAbilityEvidence * Share, TEXT("ability"));
}
