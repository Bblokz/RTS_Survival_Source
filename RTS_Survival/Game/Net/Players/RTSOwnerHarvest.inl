void UHarvester::SetupPlayerResourceManagerReference(const UWorld* World)
{
	// In co-op delivery resolves the current owner at the drop-off.
	if (FRTSPlayers::HasMatchRoles())
	{
		return;
	}
	if (not GetIsOwnedByHumanPlayer())
	{
		return;
	}
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (not IsValid(PlayerController))
	{
		return;
	}
	const ACPPController* CPPController = Cast<ACPPController>(PlayerController);
	// The pre-game hangar (ability preview) has no ACPPController and no resources to harvest into.
	if (not IsValid(CPPController) && FRTS_Statics::GetIsInPreGameHangar(this))
	{
		return;
	}
	if (not IsValid(CPPController))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this,
		                                                  "PlayerController",
		                                                  "SetupPlayerResourceManagerReference");
		return;
	}
	// As in GetIsOwnedByHumanPlayer: without an RTS component the harvester counts as the human's.
	const AActor* Owner = GetOwner();
	const URTSComponent* OwnerRTSComponent = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	const int32 ResourcePlayer = IsValid(OwnerRTSComponent)
		                             ? OwnerRTSComponent->GetOwningPlayer()
		                             : HarvesterAutonomousPrivate::HumanPlayer;
	auto* ResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, ResourcePlayer);
	M_PlayerResourceManager = ResourceManager;
	if (not IsValid(ResourceManager))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this,
		                                                  "PlayerResourceManager",
		                                                  "SetupPlayerResourceManagerReference");
	}
}
