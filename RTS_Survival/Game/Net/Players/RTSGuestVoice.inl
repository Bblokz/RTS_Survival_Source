void UPlayerAudioController::PrepareGuestVoiceBank()
{
	auto* const Driver = GetOwner();
	if (bM_GuestVoiceSetupAttempted || bM_RemoteAudio || not IsValid(Driver)
		|| not FRTSNetRole::GetIsConnectedClient(*this) || not FRTSControllerBinding::Local(Driver))
	{
		return;
	}
	bM_GuestVoiceSetupAttempted = true;
	// These are local Blueprint assets. A replicated controller can miss the normal startup call.
	if (M_UnitVoiceLineData.IsEmpty())
	{
		static const FName Setup(TEXT("SetupPlayerAudio"));
		UFunction* const Function = Driver->FindFunction(Setup);
		if (Function && not Function->NumParms && not Function->HasAnyFunctionFlags(FUNC_Net))
		{
			Driver->ProcessEvent(Function, nullptr);
		}
	}
	// Some controller variants install only the announcer or a subset of the unit banks.
	const auto EnsureBank = [this, Driver](const ERTSVoiceLineUnitType Unit, const FName Setup)
	{
		if (M_UnitVoiceLineData.Contains(Unit))
		{
			return;
		}
		UFunction* const Function = Driver->FindFunction(Setup);
		if (Function && not Function->NumParms && not Function->HasAnyFunctionFlags(FUNC_Net))
		{
			Driver->ProcessEvent(Function, nullptr);
		}
	};
	EnsureBank(ERTSVoiceLineUnitType::LightTank, TEXT("SetupLightVehicleVoiceLInes"));
	EnsureBank(ERTSVoiceLineUnitType::Scavengers, TEXT("SetupScavengerVoiceLines"));
	PrepareGuestAnnouncerBank(*Driver);
	UE_LOG(LogTemp, Display, TEXT("RTS_GUEST_VOICE units=%d announcer=%d"), M_UnitVoiceLineData.Num(),
		M_AnnouncerVoiceLineData.VoiceLines.Num());
}

void UPlayerAudioController::PrepareGuestAnnouncerBank(AActor& Driver)
{
	if (not M_AnnouncerVoiceLineData.VoiceLines.IsEmpty())
	{
		return;
	}
	// The unit setup may already have run without this part, and running it twice reports duplicate unit lines.
	static const FName Lines(TEXT("GetAnnouncerVoiceLines"));
	UFunction* const Function = Driver.FindFunction(Lines);
	const auto* const Bank = Function ? CastField<FStructProperty>(Function->ChildProperties) : nullptr;
	if (not Bank || Function->NumParms != 1 || not Bank->HasAnyPropertyFlags(CPF_OutParm)
		|| Bank->Struct != FAnnouncerVoiceLineData::StaticStruct())
	{
		return;
	}
	FStructOnScope Frame(Function);
	Driver.ProcessEvent(Function, Frame.GetStructMemory());
	InitAnnouncerVoiceLines(*Bank->ContainerPtrToValuePtr<FAnnouncerVoiceLineData>(Frame.GetStructMemory()));
}
