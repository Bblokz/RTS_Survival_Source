// Copyright (C) Bas Blokzijl - All rights reserved.

void UAttachedWeaponAbilityComponent::ExecuteAttachedWeaponAbility(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (TargetLocation.IsNearlyZero())
	{
		return;
	}

	if (M_AttachedWeapons.IsEmpty())
	{
		return;
	}

	if (M_FireState.bM_IsFiring)
	{
		StopAttachedWeaponAbilityFire();
	}

	M_FireState.M_TargetLocation = TargetLocation;
	M_TargetingData.SetTargetGround(TargetLocation);
	ForceReloadAllWeapons();
	StartFireLoop();
}

void UAttachedWeaponAbilityComponent::StartFireLoop()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (M_FireState.bM_IsFiring)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	if (M_AttachedWeaponAbilitySettings.TotalWeaponFireTime <= 0.0f)
	{
		RTSFunctionLibrary::ReportError("AttachedWeaponAbilityComponent: TotalWeaponFireTime must be > 0.");
		return;
	}

	HandleFireLoop();

	FTimerDelegate FireLoopDelegate;
	TWeakObjectPtr<UAttachedWeaponAbilityComponent> WeakThis(this);
	FireLoopDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		UAttachedWeaponAbilityComponent* StrongThis = WeakThis.Get();
		StrongThis->HandleFireLoop();
	});
	World->GetTimerManager().SetTimer(
		M_FireState.M_FireLoopTimerHandle,
		FireLoopDelegate,
		M_FireLoopIntervalSeconds,
		true);

	FTimerDelegate StopFireDelegate;
	StopFireDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		UAttachedWeaponAbilityComponent* StrongThis = WeakThis.Get();
		StrongThis->HandleStopFiring();
	});
	World->GetTimerManager().SetTimer(
		M_FireState.M_StopFireTimerHandle,
		StopFireDelegate,
		M_AttachedWeaponAbilitySettings.TotalWeaponFireTime,
		false);

	M_FireState.bM_IsFiring = true;
}

void UAttachedWeaponAbilityComponent::HandleFireLoop()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not IsValid(GetOwner()))
	{
		return;
	}

	const FVector OwnerLocation = GetOwner()->GetActorLocation();
	const FVector TargetOffset = M_FireState.M_TargetLocation - OwnerLocation;
	const float TargetOffsetSize = TargetOffset.Size();
	if (TargetOffsetSize <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	M_TargetDirectionVectorWorldSpace = TargetOffset / TargetOffsetSize;

	for (const TObjectPtr<UWeaponState>& Weapon : M_AttachedWeapons)
	{
		if (not IsValid(Weapon))
		{
			continue;
		}
		Weapon->Fire(M_FireState.M_TargetLocation);
	}
}
