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
}
