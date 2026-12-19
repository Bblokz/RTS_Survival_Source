// Copyright (C) Bas Blokzijl - All rights reserved.

bool UFreezeStrikeSubsystem::TryPickTarget(const bool bIgnoreClusterLimits, const int32 FiringPlayer,
                                           FVector& OutTargetLocation) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		return false;
	}
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	TArray<FFreezeStrikeTargetCandidate> Candidates;
	CollectTargetCandidates(*GameUnitManager, FiringPlayer, Candidates);

	FFreezeStrikeTargetTuning Tuning;
	Tuning.StrikeRadius = Settings->StrikeRadius;
	if (bIgnoreClusterLimits)
	{
		return FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, OutTargetLocation);
	}
	Tuning.MinClusterWeight = Settings->MinClusterWeight;
	Tuning.HqSafeRadius = Settings->HqSafeRadius;
	const ANomadicVehicle* PlayerHq = nullptr;
	if (FRTSPlayers::HasMatchRoles())
	{
		if (FRTSPlayers::AreHostile(FiringPlayer, FRTSMatchSlots::Host))
		{
			PlayerHq = EnemyMissionPlayers::LivingHQ(this, FRTSMatchSlots::Host);
		}
		const auto* GuestHQ = FRTSPlayers::AreHostile(FiringPlayer, FRTSMatchSlots::Guest)
			? EnemyMissionPlayers::LivingHQ(this, FRTSMatchSlots::Guest) : nullptr;
		if (GuestHQ)
		{
			Tuning.GuestHqLocation = GuestHQ->GetActorLocation();
		}
	}
	else
	{
		PlayerHq = GameUnitManager->GetPlayerHQ();
	}
	Tuning.bHasHq = IsValid(PlayerHq);
	Tuning.HqLocation = Tuning.bHasHq ? PlayerHq->GetActorLocation() : FVector::ZeroVector;
	return FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, OutTargetLocation);
}
