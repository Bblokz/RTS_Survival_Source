// Copyright (C) Bas Blokzijl - All rights reserved.

void USecureBaseMission::PollAssaultTrigger()
{
	UWorld* const World = GetWorld();
	if (World == nullptr || bM_HasAssaultResponseStarted)
	{
		return;
	}
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		if (auto* const HealthPawn = Cast<AHpPawnMaster>(*It); HealthPawn && not HealthPawn->IsUnitAlive())
		{
			continue;
		}
		APawn* const Pawn = *It;
		if (not IsValid(Pawn) || not GetIsInAssaultTrigger(Pawn->GetActorLocation()))
		{
			continue;
		}
		const URTSComponent* const RTSComponent = Pawn->FindComponentByClass<URTSComponent>();
		if (not IsValid(RTSComponent) || not FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer()))
		{
			continue;
		}
		if (not Pawn->IsUnitAlive())
		{
			continue;
		}
		M_AssaultPlayer = RTSComponent->GetOwningPlayer();
		StartAssaultResponse();
		return;
	}
}
