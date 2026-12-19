// Copyright (C) Bas Blokzijl - All rights reserved.

void UPlayerAudioController::PlayVoiceLine(const AActor* PrimarySelectedUnit,
                                           ERTSVoiceLine VoiceLineType,
                                           bool bForcePlay,
                                           const bool bQueueIfNotPlayed)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		const int32 Speaker = FRTSPlayers::GetOwningPlayerOfActor(PrimarySelectedUnit);
		if (FRTSPlayers::IsValidPlayer(Speaker) && not FRTSPlayerStates::IsLocalPlayer(this, Speaker))
		{
			return;
		}
	}
	if (bM_RemoteAudio)
	{
		return;
	}
	if (auto* Binding = FRTSPlayers::HasMatchRoles() ? FRTSControllerBinding::Find(GetOwner()) : nullptr)
	{
		if (FRTSNetRole::GetIsConnectedClient(*this) && Binding->Phase != EOwnerPhase::Interactive)
		{
			// Snapshot cues may precede the local owner baseline. Never play stale cues after detach.
			constexpr int32 MaxDeferred = 16;
			if (Binding->WaitingForVoiceBaseline() && IsValid(PrimarySelectedUnit) && M_DeferredCues.Num() < MaxDeferred)
			{
				M_DeferredCues.Add(FDeferredCue{PrimarySelectedUnit, VoiceLineType, bForcePlay, bQueueIfNotPlayed});
			}
			return;
		}
		++Binding->VoiceRequests;
		if (auto* Smoke = FRTSOwnerSmoke::Get(this); Smoke && VoiceLineType == ERTSVoiceLine::SelectAnnoyed)
		{
			++Smoke->Voices;
		}
	}
	RTSNoticeRouting::Count(GetWorld(), TEXT("Voice"));
#if RTS_WITH_MAP_TESTS
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) && FRTSNetSmokeFight::Enabled()
		&& not (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
		&& FRTSPlayers::GetOwningPlayerOfActor(PrimarySelectedUnit) == RTSPlayers::FirstAIPlayer)
	{
		FRTSNetSmokeFight::Counter(TEXT("client_radio"), 1);
	}
#endif
	if (VoiceLineType == ERTSVoiceLine::None)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Attempted to play None as voice line in PlayVoiceLine"));
		return;
	}
	if (bM_SuppressRegularVoiceLines)
	{
		return;
	}
	ERTSVoiceLineUnitType UnitType;
	if (not GetValidVoiceLineTypeForUnit(PrimarySelectedUnit, UnitType))
	{
		return;
	}
	AdjustVoiceLineForCombatSituation(PrimarySelectedUnit, VoiceLineType, UnitType, bForcePlay);
	AdjustVoiceLineForExpandedNomadic(PrimarySelectedUnit, VoiceLineType);
	USoundBase* VoiceLine = GetVoiceLineFromTypes(UnitType, VoiceLineType);
	if (not IsValid(VoiceLine))
	{
		return;
	}
	PlayAudio(VoiceLine, VoiceLineType, bForcePlay, bQueueIfNotPlayed);
}
