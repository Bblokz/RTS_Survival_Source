// Copyright (C) Bas Blokzijl - All rights reserved.

bool UEnemyUnitAbilityAIComponent::TryThrowGrenade(const FEnemyAbilityUnitContext& Context,
                                                   const TArray<FUnitAbilityEntry>& Card,
                                                   const UEnemyUnitAbilityAISettings& Settings,
                                                   const float NowSeconds)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	const bool bHasReadyGrenade = Card.ContainsByPredicate([](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == EAbilityID::IdThrowGrenade && Entry.CooldownRemaining <= 0;
	});
	if (not bHasReadyGrenade)
	{
		return false;
	}
	EEnemyGrenadeRejection Rejection = EEnemyGrenadeRejection::WrongTargetKind;
	if (not GetIsSquadReadyToThrow(Context, Settings, Rejection))
	{
		++M_Stats.GrenadeRejections[static_cast<int32>(Rejection)];
		return false;
	}
	for (const FUnitAbilityEntry& Entry : Card)
	{
		if (Entry.AbilityId != EAbilityID::IdThrowGrenade || Entry.CooldownRemaining > 0)
		{
			continue;
		}
		const UGrenadeComponent* GrenadeComponent = FindGrenadeComponentOfType(Context.UnitActor, Entry.CustomType);
		if (not IsValid(GrenadeComponent))
		{
			continue;
		}
		const EGrenadeAbilityType GrenadeAbility = static_cast<EGrenadeAbilityType>(Entry.CustomType);
		// Planted charges require a player-selected location, not the infantry clustering heuristic.
		if (GrenadeAbility == EGrenadeAbilityType::BreachCharge)
		{
			continue;
		}
		const EEnemyGrenadeUsage Usage = FEnemyAbilityUsageProfiles::GetGrenadeUsage(GrenadeAbility);
		FVector AimLocation;
		if (not TryFindGrenadeAimLocation(Context, *GrenadeComponent, Usage, Settings, AimLocation, Rejection))
		{
			continue;
		}
		if (Context.Commands->ThrowGrenadeBeforeActiveCommand(AimLocation, GrenadeAbility) != ECommandQueueError::NoError)
		{
			Rejection = EEnemyGrenadeRejection::OrderRefused;
			continue;
		}
		RegisterGrenadeThrow(Context, *GrenadeComponent, AimLocation, Settings, NowSeconds);
		DebugAbilityUse(Context, EAbilityID::IdThrowGrenade, UEnum::GetValueAsString(GrenadeAbility));
		return true;
	}
	++M_Stats.GrenadeRejections[static_cast<int32>(Rejection)];
	return false;
}

bool UEnemyUnitAbilityAIComponent::TryFindGrenadeAimLocation(const FEnemyAbilityUnitContext& Context,
                                                             const UGrenadeComponent& GrenadeComponent,
                                                             const EEnemyGrenadeUsage GrenadeUsage,
                                                             const UEnemyUnitAbilityAISettings& Settings,
                                                             FVector& OutAimLocation,
                                                             EEnemyGrenadeRejection& OutRejection)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	AActor* Target = Context.CombatTarget.Get();
	const EEnemyAbilityTargetKind TargetKind = GetTargetKind(Target);
	if (GrenadeComponent.GetGrenadeAbilityType() == EGrenadeAbilityType::RusVehicleMolotov
		&& not FRTSPlayers::IsActorHostileToPlayer(Target, GetControlledPlayer()))
	{
		OutRejection = EEnemyGrenadeRejection::WrongTargetKind;
		return false;
	}
	const bool bIsHardTarget = TargetKind == EEnemyAbilityTargetKind::Armor
		|| (TargetKind == EEnemyAbilityTargetKind::Structure && GrenadeUsage == EEnemyGrenadeUsage::AnyTarget);
	if (GrenadeUsage != EEnemyGrenadeUsage::AntiInfantry && bIsHardTarget)
	{
		OutAimLocation = Target->GetActorLocation();
		OutRejection = EEnemyGrenadeRejection::TargetNearlyDead;
		if (not GetIsTargetHealthWorthAbility(Target, Settings))
		{
			return false;
		}
	}
	else if (GrenadeUsage != EEnemyGrenadeUsage::AntiArmor && TargetKind == EEnemyAbilityTargetKind::Infantry)
	{
		OutRejection = EEnemyGrenadeRejection::TooFewInBlast;
		if (not TryFindInfantryAimLocation(Target->GetActorLocation(), GrenadeComponent.GetGrenadeAoeRange(), Settings,
		                                   OutAimLocation))
		{
			return false;
		}
	}
	else
	{
		OutRejection = EEnemyGrenadeRejection::WrongTargetKind;
		return false;
	}
	OutRejection = EEnemyGrenadeRejection::Claimed;
	if (GetIsGrenadeTargetClaimed(OutAimLocation))
	{
		return false;
	}
	// On hold position the squad may not walk; otherwise a short walk is fine but a long one lets the target leave.
	OutRejection = EEnemyGrenadeRejection::OutOfReach;
	if (Context.bIsOnHoldPosition && GrenadeComponent.GetGrenadeAbilityType() == EGrenadeAbilityType::RusVehicleMolotov)
	{
		return UGrenadeComponent::IsVehicleMolotovPosition(Target->GetActorTransform(),
			Context.UnitActor->GetActorLocation(), GrenadeComponent.GetThrowRange());
	}
	const float ReachMultiplier = Context.bIsOnHoldPosition ? 1.f : Settings.GrenadeWalkRangeMultiplier;
	const float Distance = FVector::Dist(Context.UnitActor->GetActorLocation(), OutAimLocation);
	return Distance <= GrenadeComponent.GetThrowRange() * ReachMultiplier;
}

bool UEnemyUnitAbilityAIComponent::TryUseRifleGrenadeVolley(const FEnemyAbilityUnitContext& Context,
                                                            const TArray<FUnitAbilityEntry>& Card,
                                                            const UEnemyUnitAbilityAISettings& Settings,
                                                            const float NowSeconds)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	const bool bHasReadyVolley = Card.ContainsByPredicate([](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == EAbilityID::IdAimAbility
			&& Entry.CustomType == static_cast<int32>(EAimAbilityType::RifleGrenadeVolley)
			&& Entry.CooldownRemaining <= 0;
	});
	if (not bHasReadyVolley || not Context.bMayUseQueuedAbilities)
	{
		return false;
	}
	const URifleGrenadeVolleyAimAbilityComponent* Volley =
		Context.UnitActor->FindComponentByClass<URifleGrenadeVolleyAimAbilityComponent>();
	if (not IsValid(Volley))
	{
		return false;
	}
	const float AoeRadius = Volley->GetAimAbilityRadius();
	FVector AimLocation;
	if (not TryFindRifleGrenadeVolleyAim(Context, Volley->GetAimAbilityRange(), AoeRadius, Settings, AimLocation))
	{
		return false;
	}
	if (Context.Commands->AimAbilityBeforeActiveCommand(AimLocation, EAimAbilityType::RifleGrenadeVolley)
		!= ECommandQueueError::NoError)
	{
		return false;
	}
	FEnemyGrenadeTargetClaim Claim;
	Claim.Location = AimLocation;
	Claim.Radius = AoeRadius;
	Claim.ExpireSeconds = NowSeconds + Settings.TargetClaimSeconds;
	M_GrenadeClaims.Add(Claim);
	++M_Stats.GrenadesThrown;
#if !UE_BUILD_SHIPPING || RTS_WITH_MAP_TESTS
	OnEnemyUnitAbilityUsedForTest.Broadcast(Context.UnitActor, EAbilityID::IdAimAbility, AimLocation);
#endif
	DebugAbilityUse(Context, EAbilityID::IdAimAbility, TEXT("RifleGrenadeVolley"));
	return true;
}

bool UEnemyUnitAbilityAIComponent::TryFindRifleGrenadeVolleyAim(const FEnemyAbilityUnitContext& Context,
                                                                const float Range, const float AoeRadius,
                                                                const UEnemyUnitAbilityAISettings& Settings,
                                                                FVector& OutAimLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	AActor* Target = Context.CombatTarget.Get();
	if (not IsValid(Target) || not FRTSPlayers::IsActorHostileToPlayer(Target, GetControlledPlayer()))
	{
		return false;
	}
	const EEnemyAbilityTargetKind TargetKind = GetTargetKind(Target);
	if (TargetKind == EEnemyAbilityTargetKind::Armor)
	{
		// Shaped charges: only on a vehicle with enough health left to be worth the cooldown.
		OutAimLocation = Target->GetActorLocation();
		if (not GetIsTargetHealthWorthAbility(Target, Settings))
		{
			return false;
		}
	}
	else if (TargetKind != EEnemyAbilityTargetKind::Infantry
		|| not TryFindInfantryAimLocation(Target->GetActorLocation(), AoeRadius, Settings, OutAimLocation))
	{
		return false;
	}
	if (GetIsGrenadeTargetClaimed(OutAimLocation))
	{
		return false;
	}
	const float ReachMultiplier = Context.bIsOnHoldPosition ? 1.f : Settings.GrenadeWalkRangeMultiplier;
	return FVector::Dist(Context.UnitActor->GetActorLocation(), OutAimLocation) <= Range * ReachMultiplier;
}
