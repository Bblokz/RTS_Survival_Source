// Copyright (C) Bas Blokzijl - All rights reserved.

void UWeaponState::FireSingleShot()
{
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (FRTSNetRole::BlockClientFire(World))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(World);
#endif
	}
	if (M_CurrentMagCapacity > 0)
	{
		if (not bM_IsOnCooldown)
		{
			if (FRTSNetRole::GetIsNetworkedMatch(World))
			{
				NetNoteTrigger(1, 0.f);
			}
			CreateLaunchVfx(
				GetLaunchAndForwardVector().Key,
				GetLaunchAndForwardVector().Value);
			if (GetShouldPlayWeaponAnimationBeforeFire() && IsValid(WeaponOwner.GetObject()))
			{
				WeaponOwner->PlayWeaponAnimation(WeaponIndex, M_WeaponFireMode, WeaponData.WeaponCalibre);
			}
			WeaponDataSmallArmsMuzzleAudit::NoteBatchedRoundFired(
				M_SmallArmsMuzzle.MuzzleClass, M_WeaponName, M_WeaponFireMode);
			FireWeaponSystem();
			M_CurrentMagCapacity--;
			OnMagConsumed.Broadcast(M_CurrentMagCapacity);
			CoolDown();
		}
		else
		{
			// Sets the cooldown timer to exe OnCoolDownFinished in cooldown + flux seconds.
			CoolDown();
		}
	}
	else if (not bM_IsReloading)
	{
		// Sets the reload timer to exe OnFinishedReload in reload + flux seconds.
		Reload();
	}
}

void UWeaponState::FireSingleBurst()
{
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (FRTSNetRole::BlockClientFire(World))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(World);
#endif
	}
	// If the weapon was cut shooting prematurely OnCooldown will be set to false however bullets still remain so only
	// checking agains M_AmountLeftInBurst will deadlock the weapon.
	if (bM_IsOnCooldown && M_AmountLeftInBurst > 0)
	{
		return;
	}
	// Check if there are enough bullets left for the burst.
	if (M_CurrentMagCapacity >= M_MaxBurstAmount)
	{
		if (not bM_IsOnCooldown)
		{
			CreateLaunchVfx(
				GetLaunchAndForwardVector().Key,
				GetLaunchAndForwardVector().Value);
			if (GetShouldPlayWeaponAnimationBeforeFire() && IsValid(WeaponOwner.GetObject()))
			{
				WeaponOwner->PlayWeaponAnimation(WeaponIndex, M_WeaponFireMode, WeaponData.WeaponCalibre);
			}
			InitSingleBurstMode();
		}
	}
	else
	{
		// Sets the reload timer to exe OnFinishedReload in reload + flux seconds.
		Reload();
	}
}

void UWeaponState::InitSingleBurstMode()
{
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (FRTSNetRole::BlockClientFire(World))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(World);
#endif
	}
	bM_IsOnCooldown = true;
	M_AmountLeftInBurst = FMath::Min(M_CurrentMagCapacity, M_MaxBurstAmount);
	World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);

	const float BurstSpeed = GetTimeWithFlux(M_BurstCooldown, WeaponData.CooldownFlux);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		NetNoteTrigger(M_AmountLeftInBurst, BurstSpeed);
	}

	// FireSingleBurst drew the launch effect of the first round just before this.
	M_SmallArmsMuzzle.bIsBurstStartRoundPending = true;
	// Immediate call to OnSingleBurst, del bound on Init.
	M_BurstModeDel.ExecuteIfBound();

	// Loop OnSingleBurst till timer is invalidated.
	World->GetTimerManager().SetTimer(M_WeaponTimerHandle, M_BurstModeDel, BurstSpeed, true);
}

void UWeaponState::OnSingleBurst()
{
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (FRTSNetRole::BlockClientFire(World))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(World);
#endif
	}
	DrawBatchedSmallArmsMuzzleForBurstRound();
	WeaponDataSmallArmsMuzzleAudit::NoteBatchedRoundFired(M_SmallArmsMuzzle.MuzzleClass, M_WeaponName, M_WeaponFireMode);
	M_CurrentMagCapacity--;
	M_AmountLeftInBurst--;
	OnMagConsumed.Broadcast(M_CurrentMagCapacity);
	FireWeaponSystem();
	if (M_AmountLeftInBurst <= 0)
	{
		OnStopBurstMode();
	}
}

void UWeaponState::FireRandomBurst()
{
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (FRTSNetRole::BlockClientFire(World))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(World);
#endif
	}
	if (M_CurrentMagCapacity > 0)
	{
		if (not bM_IsOnCooldown)
		{
			InitRandomBurst();
		}
	}
	else
	{
		// Sets the reload timer to exe OnFinishedReload in reload + flux seconds.
		Reload();
	}
}

void UWeaponState::InitRandomBurst()
{
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (FRTSNetRole::BlockClientFire(World))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(World);
#endif
	}
	bM_IsOnCooldown = true;
	bM_BurstLaunchSoundPlayed = false;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
	}
#endif
	M_AmountLeftInBurst = FMath::RandRange(M_MinBurstAmount, M_MaxBurstAmount);
	if (M_CurrentMagCapacity < M_AmountLeftInBurst)
	{
		M_AmountLeftInBurst = M_CurrentMagCapacity;
	}
	World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);

	// One time animation for the full burst (per-round weapons play theirs in OnRandomBurst).
	if (not WeaponData.bPlayFireAnimationPerBurstRound && IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->PlayWeaponAnimation(WeaponIndex, M_WeaponFireMode, WeaponData.WeaponCalibre);
	}


	const float BurstCooldown = GetTimeWithFlux(M_BurstCooldown, WeaponData.CooldownFlux);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		NetNoteTrigger(M_AmountLeftInBurst, BurstCooldown);
	}

	if (not bM_CreateShellCaseOnEachRandomBurst)
	{
		// Create full shell effect for the entire burst
		WeaponShellCase.SpawnShellCaseStartRandomBurst(M_AmountLeftInBurst);
	}

	// Immediate call to OnRandomBurst, del bound on Init.
	M_BurstModeDel.ExecuteIfBound();

	// A burst of one round has already stopped (and set its cooldown); looping it would fire a second round.
	if (M_AmountLeftInBurst <= 0)
	{
		return;
	}
	// Loop OnSingleBurst till timer is invalidated.
	World->GetTimerManager().SetTimer(M_WeaponTimerHandle, M_BurstModeDel, BurstCooldown, true);
}

void UWeaponState::OnRandomBurst()
{
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (FRTSNetRole::BlockClientFire(World))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(World);
#endif
	}
	// Create launch vfx and sfx with possible ground smokes but no shell case.
	CreateLaunchVfx(
		GetLaunchAndForwardVector().Key,
		GetLaunchAndForwardVector().Value, bM_CreateShellCaseOnEachRandomBurst);
	WeaponDataSmallArmsMuzzleAudit::NoteBatchedRoundFired(M_SmallArmsMuzzle.MuzzleClass, M_WeaponName, M_WeaponFireMode);
	if (WeaponData.bPlayFireAnimationPerBurstRound && GetShouldPlayWeaponAnimationBeforeFire()
		&& IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->PlayWeaponAnimation(WeaponIndex, M_WeaponFireMode, WeaponData.WeaponCalibre);
	}

	M_CurrentMagCapacity--;
	M_AmountLeftInBurst--;
	FireWeaponSystem();

	if (M_AmountLeftInBurst <= 0)
	{
		OnStopBurstMode();
	}
}

void UWeaponState::OnStopBurstMode()
{
	bM_NetLoop = false;
	RTS_NET_WEAPON_WRITE(BurstEnd);
	// Clear burst timer.
	if (World)
	{
		World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);
		// Notify once per completed burst (after all bullets of that burst were spent)
		OnMagConsumed.Broadcast(M_CurrentMagCapacity);
		if (M_CurrentMagCapacity > 0)
		{
			// cooldown weapon, if no bullets left the fire function will call reload.
			const float CoolDownTime = GetTimeWithFlux(WeaponData.BaseCooldown, WeaponData.CooldownFlux);
			World->GetTimerManager().SetTimer(M_WeaponTimerHandle, M_CoolDownDel, CoolDownTime, false);
		}
	}
}

float UWeaponState::GetAverageRoundsPerMinute() const
{
	constexpr float SecondsPerMinute = 60.f;
	const int32 MagCapacity = FMath::Max(WeaponData.MagCapacity, 1);
	float Rounds = MagCapacity;
	float Seconds = WeaponData.ReloadSpeed;
	if (M_WeaponFireMode == EWeaponFireMode::Single || M_MaxBurstAmount <= 0)
	{
		Seconds += FMath::Max(MagCapacity - 1, 1) * WeaponData.BaseCooldown;
	}
	else
	{
		const bool bIsSingleBurst = M_WeaponFireMode == EWeaponFireMode::SingleBurst;
		const float RoundsPerBurst = bIsSingleBurst
			                             ? M_MaxBurstAmount
			                             : FMath::Max((M_MinBurstAmount + M_MaxBurstAmount) * 0.5f, 1.f);
		// A single burst never starts with less than a full burst left: it reloads instead.
		const int32 Bursts = FMath::Max(bIsSingleBurst
			                                ? MagCapacity / M_MaxBurstAmount
			                                : FMath::CeilToInt(MagCapacity / RoundsPerBurst), 1);
		Rounds = bIsSingleBurst ? FMath::Min(Bursts * M_MaxBurstAmount, MagCapacity) : MagCapacity;
		Seconds += FMath::Max(Rounds - Bursts, 0.f) * M_BurstCooldown + (Bursts - 1) * WeaponData.BaseCooldown;
	}
	return Seconds > 0.f ? Rounds * SecondsPerMinute / Seconds : 0.f;
}
