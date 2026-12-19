void AMissionManager::TickCommandVehicleWarningSystem(FMissionCommandVehicleWarningState& Warning)
{
	if (not Warning.GetIsActive())
	{
		return;
	}

	ATankMaster* CommandVehicle = Warning.GetCommandVehicle();
	if (not RTSFunctionLibrary::RTSIsValid(CommandVehicle))
	{
		Warning.Reset();
		return;
	}

	UHealthComponent* HealthComponent = CommandVehicle->GetHealthComponent();
	if (not IsValid(HealthComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning tracking stopped because the health component became invalid.");
		Warning.Reset();
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		Warning.Reset();
		return;
	}

	if (not Warning.TryBeginTrigger(
		HealthComponent->GetHealthPercentage(),
		World->GetTimeSeconds()))
	{
		return;
	}

	TriggerCommandVehicleWarning(Warning);
}

void AMissionManager::TriggerCommandVehicleWarning(FMissionCommandVehicleWarningState& Warning)
{
	ATankMaster* CommandVehicle = Warning.GetCommandVehicle();
	if (not RTSFunctionLibrary::RTSIsValid(CommandVehicle))
	{
		Warning.Reset();
		return;
	}

	Warning.CleanupTransientEffects();
	SpawnCommandVehicleWarningEffects(Warning, CommandVehicle);
	PlayCommandVehicleWarningPortrait(Warning);
}

void AMissionManager::SpawnCommandVehicleWarningEffects(FMissionCommandVehicleWarningState& Warning, ATankMaster* CommandVehicle)
{
	if (not RTSFunctionLibrary::RTSIsValid(CommandVehicle))
	{
		return;
	}

	USceneComponent* AttachComponent = CommandVehicle->GetRootComponent();
	if (not IsValid(AttachComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning could not spawn attached effects because the vehicle root is invalid.");
		return;
	}

	SpawnCommandVehicleWarningVFX(Warning, AttachComponent);
	SpawnCommandVehicleWarningSound(Warning, AttachComponent);
}

void AMissionManager::SpawnCommandVehicleWarningVFX(FMissionCommandVehicleWarningState& Warning, USceneComponent* AttachComponent)
{
	if (not IsValid(AttachComponent))
	{
		return;
	}

	UNiagaraSystem* OneShotVFX = Warning.GetOneShotVFX();
	if (not IsValid(OneShotVFX))
	{
		return;
	}

	UNiagaraComponent* NiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
		OneShotVFX,
		AttachComponent,
		NAME_None,
		Warning.GetCommanderOffset(),
		FRotator::ZeroRotator,
		Warning.GetVFXScale(),
		EAttachLocation::KeepRelativeOffset,
		true,
		ENCPoolMethod::None,
		true,
		true);
	Warning.SetWarningNiagaraComponent(NiagaraComponent);
}

void AMissionManager::SpawnCommandVehicleWarningSound(FMissionCommandVehicleWarningState& Warning, USceneComponent* AttachComponent)
{
	if (not IsValid(AttachComponent))
	{
		return;
	}

	USoundBase* OneShotSound = Warning.GetOneShotSound();
	if (not IsValid(OneShotSound))
	{
		return;
	}

	constexpr float DefaultVolumeMultiplier = 1.0f;
	constexpr float DefaultPitchMultiplier = 1.0f;
	constexpr float StartTimeSeconds = 0.0f;
	UAudioComponent* AudioComponent = UGameplayStatics::SpawnSoundAttached(
		OneShotSound,
		AttachComponent,
		NAME_None,
		Warning.GetCommanderOffset(),
		EAttachLocation::KeepRelativeOffset,
		true,
		DefaultVolumeMultiplier,
		DefaultPitchMultiplier,
		StartTimeSeconds,
		Warning.GetSoundAttenuation(),
		Warning.GetSoundConcurrency(),
		true);
	Warning.SetWarningAudioComponent(AudioComponent);
}

void AMissionManager::PlayCommandVehicleWarningPortrait(FMissionCommandVehicleWarningState& Warning)
{
	USoundBase* PortraitVoiceLine = Warning.GetNextPortraitVoiceLine();
	if (not IsValid(PortraitVoiceLine))
	{
		return;
	}

	UPlayerPortraitManager* PlayerPortraitManager = FRTS_Statics::GetPlayerPortraitManager(this);
	if (not IsValid(PlayerPortraitManager))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning could not play its portrait because PlayerPortraitManager is invalid.");
		return;
	}

	PlayerPortraitManager->PlayPortrait(
		Warning.GetPortraitType(),
		PortraitVoiceLine);
}
