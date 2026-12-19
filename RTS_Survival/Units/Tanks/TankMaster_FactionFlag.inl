void ATankMaster::BeginPlay_SetFactionFlagPrimitiveDataIndex()
{
	FRTS_FactionFlags::SetupFactionFlagsForActorPrimitives(this);
	if (not FRTSPlayers::HasMatchRoles() || not GetIsValidRTSComponent())
	{
		return;
	}
	// The guest can receive the authoritative pawn owner after BeginPlay.
	RTSComponent->OnOwningPlayerChanged.AddWeakLambda(this,
		[WeakTank = TWeakObjectPtr<ATankMaster>(this)](uint8, uint8)
		{
			FRTS_FactionFlags::SetupFactionFlagsForActorPrimitives(WeakTank.Get());
		});
}
