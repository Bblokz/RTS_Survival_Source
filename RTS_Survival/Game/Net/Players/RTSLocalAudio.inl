void UPlayerAudioController::BeginPlay()
{
	Super::BeginPlay();
	if (FRTSPlayers::HasMatchRoles())
	{
		auto* Binding = FRTSControllerBinding::Find(GetOwner());
		if (not FRTSControllerBinding::Local(GetOwner()) || (Binding && not Binding->StartAudio()))
		{
			bM_RemoteAudio = true;
			SetComponentTickEnabled(false);
			return;
		}
	}
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsNetworkedMatch(GetWorld()) && not FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		FRTSNetSmokeFight::RegisterCounter(GetWorld(), TEXT("client_radio"));
	}
#endif
	// Spawn an audio component on our owner
	if (AActor* Owner = GetOwner())
	{
		M_VoiceLineAudioComponent = NewObject<UAudioComponent>(Owner);
		M_VoiceLineAudioComponent->SetupAttachment(Owner->GetRootComponent());
		M_VoiceLineAudioComponent->RegisterComponent();
		M_VoiceLineAudioComponent->OnAudioFinished.AddDynamic(
			this, &UPlayerAudioController::HandleAudioFinished
		);
		M_VoiceLineAudioComponent->OnAudioPlaybackPercentNative.AddUObject(
			this, &UPlayerAudioController::OnVoiceLinePlaybackPercent);
	}
	BeginPlay_InitSpatialAudioPool();
	BeginPlay_InitOffMapAbilityAudioPool();
}

void UPlayerAudioController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (not bM_RemoteAudio)
	{
		EndPlay_ShutdownOffMapAbilityAudioPool();
		EndPlay_ShutdownSpatialAudioPool();
	}
	Super::EndPlay(EndPlayReason);
}

FVector UPlayerAudioController::GetPlayerStartLocationForOffMapAudio() const
{
	if (const auto* Binding = FRTSPlayers::HasMatchRoles() ? FRTSControllerBinding::Find(GetOwner()) : nullptr)
	{
		return Binding->Start;
	}
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return GetListenerLocationForOffMapAudio();
	}

	TArray<AActor*> PlayerStarts;
	UGameplayStatics::GetAllActorsOfClass(World, APlayerStart::StaticClass(), PlayerStarts);
	if (PlayerStarts.Num() <= 0 || not IsValid(PlayerStarts[0]))
	{
		return GetListenerLocationForOffMapAudio();
	}

	return PlayerStarts[0]->GetActorLocation();
}
