// Copyright (C) Bas Blokzijl - All rights reserved.

bool UFreezeStrikeSubsystem::TryPickStructureTarget(const int32 FiringPlayer, const TArray<FVector>& RecentTargets,
                                                    FVector& OutTargetLocation) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	TArray<FFreezeStrikeTargetCandidate> Structures;
	CollectStructureCandidates(FiringPlayer, Structures);
	FFreezeStrikeStructureTuning Tuning;
	Tuning.StrikeRadius = Settings->StrikeRadius;
	Tuning.RecentTargetWeightFactor = Settings->RecentTargetWeightFactor;
	return FreezeStrikeRules::TryPickStructureTarget(Structures, RecentTargets, Tuning, OutTargetLocation);
}

bool UFreezeStrikeSubsystem::TryPickUnitTarget(const int32 FiringPlayer, FVector& OutTargetLocation) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	// The mortar has nothing better to do: any group of units is worth the shell.
	constexpr bool bIgnoreClusterLimits = true;
	return TryPickTarget(bIgnoreClusterLimits, FiringPlayer, OutTargetLocation);
}

bool UFreezeStrikeSubsystem::FireDebugStrike()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	constexpr bool bIgnoreClusterLimits = true;
	FVector TargetLocation = FVector::ZeroVector;
	if (not TryPickTarget(bIgnoreClusterLimits, FRTSMatchSlots::FirstEnemy(), TargetLocation)
		&& not TryGetDebugFallbackTarget(TargetLocation))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_FREEZESTRIKE debug strike found no target"));
		return false;
	}
	return FireStrikeAt(TargetLocation);
}
