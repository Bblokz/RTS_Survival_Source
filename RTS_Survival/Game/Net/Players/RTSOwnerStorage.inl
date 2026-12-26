bool UResourceDropOff::GetIsOwnedByHumanPlayer() const
{
	// Quiet on purpose (called per delivery): without an RTS component a drop-off counts as the human's, as at
	// registration (GetOwningPlayer reports that case once).
	const AActor* Owner = GetOwner();
	const URTSComponent* OwnerRTSComp = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	return IsValid(OwnerRTSComp) ? FRTSPlayers::IsHumanPlayer(OwnerRTSComp->GetOwningPlayer())
		: not FRTSPlayers::HasMatchRoles();
}

UPlayerResourceManager* UResourceDropOff::GetHumanPlayerResourceManager()
{
	if (not GetIsOwnedByHumanPlayer() || not GetHoldsPlayerResources())
	{
		return nullptr;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		return FRTSPlayerStates::GetResourceManagerOfPlayer(this, GetOwningPlayer());
	}
	const auto* CachedManager = M_PlayerResourceManager.Get();
	if (not IsValid(CachedManager))
	{
		// As in GetIsOwnedByHumanPlayer: without an RTS component the drop-off counts as the human's.
		const AActor* Owner = GetOwner();
		const URTSComponent* OwnerRTSComp = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
		const int32 ResourcePlayer = IsValid(OwnerRTSComp) ? OwnerRTSComp->GetOwningPlayer() : RTSPlayers::HumanPlayer;
		M_PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, ResourcePlayer);
	}
	return GetIsValidPlayerResourceManager() ? M_PlayerResourceManager.Get() : nullptr;
}
