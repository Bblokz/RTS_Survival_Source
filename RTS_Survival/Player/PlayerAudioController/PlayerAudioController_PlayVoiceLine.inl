// Copyright (C) Bas Blokzijl - All rights reserved.

void UPlayerAudioController::PlayVoiceLine(const AActor* PrimarySelectedUnit,
                                           ERTSVoiceLine VoiceLineType,
                                           bool bForcePlay,
                                           const bool bQueueIfNotPlayed)
{
	if (FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		const int32 Speaker = FRTSPlayers::GetOwningPlayerOfActor(PrimarySelectedUnit);
		if (FRTSPlayers::IsValidPlayer(Speaker) && not FRTSPlayerStates::IsLocalPlayer(this, Speaker))
		{
			return;
		}
	}
	RTSNoticeRouting::Count(GetWorld(), TEXT("Voice"));
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsNetworkedMatch(GetWorld()) && FRTSNetSmokeFight::Enabled()
		&& not FRTSNetRole::GetIsConnectedClient(GetWorld())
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
