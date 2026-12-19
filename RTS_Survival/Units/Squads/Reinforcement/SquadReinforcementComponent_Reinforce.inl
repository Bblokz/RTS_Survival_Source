// Copyright (C) Bas Blokzijl - All rights reserved.

bool USquadReinforcementComponent::Reinforce(UReinforcementPoint* ReinforcementPoint)
{
	// A client pays for and schedules no reinforcement: refused as a squad that cannot be reinforced.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	TArray<TSubclassOf<ASquadUnit>> MissingUnitClasses;
	FVector ReinforcementLocation = FVector::ZeroVector;
	if (not CanProcessReinforcement(ReinforcementPoint, MissingUnitClasses, ReinforcementLocation))
	{
		return false;
	}

	const int32 MissingUnitCount = MissingUnitClasses.Num();
	TMap<ERTSResourceType, int32> ReinforcementCost;
	if (not TryResolveReinforcementCost(MissingUnitCount, ReinforcementCost))
	{
		return false;
	}

	if (not TryPayReinforcementCost(ReinforcementCost))
	{
		return false;
	}

	const float ReinforcementTime = CalculateReinforcementTime(MissingUnitCount);
	ScheduleReinforcement(ReinforcementTime, ReinforcementLocation, MissingUnitClasses, ReinforcementPoint);

	if constexpr (DeveloperSettings::Debugging::GReinforcementAbility_Compile_DebugSymbols)
	{
		const FString DebugText = FString::Printf(TEXT("Reinforcement scheduled - Units: %d Time: %.2fs"),
		                                          MissingUnitCount, ReinforcementTime);
		DrawReinforcementDebugString(DebugText, ReinforcementLocation + FVector::UpVector * 120.0f);
		DrawReinforcementDebugSphere(ReinforcementLocation, 85.0f, FColor::Cyan);
	}

	if (FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Find(GetWorld()))
	{
		FRTSNetEventNotes::NotePlayerNotice(GetWorld(), uint8(SquadReinforcementComponentFilePrivate::GetReinforcingPlayer(M_SquadController.Get())),
			ERTSNetNoticeKind::Announcer, uint8(EAnnouncerVoiceLineType::ReinforcementsHaveArrived), nullptr);
	}
	// The announcer speaks to the player this machine shows about that player's own squads only.
	if (not FRTSPlayerStates::IsLocalPlayer(this, SquadReinforcementComponentFilePrivate::GetReinforcingPlayer(M_SquadController.Get())))
	{
		return true;
	}
	if (ACPPController* PlayerController = FRTS_Statics::GetRTSController(this))
	{
		PlayerController->PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::ReinforcementsHaveArrived, true, false);
	}

	return true;
}
