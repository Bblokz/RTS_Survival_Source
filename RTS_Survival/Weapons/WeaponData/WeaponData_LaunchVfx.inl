// Copyright (C) Bas Blokzijl - All rights reserved.

void UWeaponState::CreateLaunchVfx(
	const FVector& LaunchLocation,
	const FVector& ForwardVector,
	const bool bCreateShellCase)
{
	if (!World)
	{
		return;
	}
	RTS_TRACE_MUZZLE(this);
	if (M_WeaponVfx.LaunchSound && ConsumeLaunchSoundForShot())
	{
		UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation(World, M_WeaponVfx.LaunchSound, LaunchLocation,
		                                                     M_WeaponVfx.LaunchAttenuation, M_WeaponVfx.LaunchConcurrency,
		                                                     WeaponData.WeaponCalibre);
	}

	CreateLaunchAndSmokeVfx(FireSocketName, ForwardVector.Rotation(), LaunchLocation);

	if (bCreateShellCase)
	{
		WeaponShellCase.SpawnShellCase();
	}
}

void UWeaponState::CreateLaunchAndSmokeVfx(
	const FName SocketName,
	const FRotator& LaunchRotation,
	const FVector& LaunchLocation)
{
	if (not MeshComponent || not M_WeaponVfx.LaunchEffectSettings.LaunchEffect)
	{
		return;
	}
	RTS_TRACE_REQUEST(M_WeaponVfx.LaunchEffectSettings.LaunchEffect);
	if (TryDrawBatchedSmallArmsMuzzle(LaunchRotation.Vector(), LaunchLocation))
	{
		RTS_TRACE_LAUNCH_EFFECT();
		return;
	}

	// Ensure (or create) the pooled component for this socket.
	UNiagaraComponent* const NiagaraComp =
		GetOrCreateLaunchNiagaraForSocket(SocketName, LaunchRotation, LaunchLocation);

	if (not NiagaraComp)
	{
		return;
	}

	switch (M_WeaponVfx.LaunchEffectSettings.UseLaunchSettings)
	{
	case EWeaponLaunchSettingsType::None:
		break;
	case EWeaponLaunchSettingsType::ColorByShellType:
		// Lazily push colors only when ShellType changed (also covers the "first time" path).
		UpdateAllCachedLaunchColorsIfShellChanged();
		break;
	case EWeaponLaunchSettingsType::DirectSetColorOnTanklaunchSmoke:
		// Color is set directly from struct values when niagara component was created; runtime update is a no-op.
		break;
	case EWeaponLaunchSettingsType::DirectLifeTimeSizeScale:
		// Settings are set directly from struct values when niagara component was created; runtime update is a no-op.
		break;
	}

	// Clean restart for this shot, then explicitly activate to be robust.
	NiagaraComp->ReinitializeSystem();
	NiagaraComp->Activate(true);
	RTS_TRACE_LAUNCH_EFFECT();
}
