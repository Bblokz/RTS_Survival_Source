void UResourceConverterComponent::OnResourceTick()
{
	if (FRTSPlayers::HasMatchRoles())
	{
		if (not bM_Enabled || not GetIsValidRTSComponent() || FRTSNetRole::GetIsConnectedClient(*this))
		{
			return;
		}
		const uint8 PlayerId = M_RTSComponent->GetOwningPlayer();
		if (not FRTSPlayers::IsHumanPlayer(PlayerId))
		{
			return;
		}
		// A capture can change the wallet while the timer keeps running.
		M_PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, PlayerId);
		if (GetIsValidPlayerResourceManager() && RTSEconomyAndOwnership::ApplyMatchConversion(
			*M_PlayerResourceManager.Get(), M_Settings.Tick.ResourceDeltas))
		{
			ShowResourceTextAtOwner(M_Settings.Tick.ResourceDeltas);
			PlayTickSoundAtOwner();
		}
		return;
	}
	if (not bM_Enabled)
	{
		return;
	}
	if (not GetIsValidRTSComponent() || not GetIsValidPlayerResourceManager())
	{
		return;
	}

	const uint8 PlayerId = M_RTSComponent->GetOwningPlayer();
	if (PlayerId != 1)
	{
		return;
	}

	// 1) Build a positive "cost" map from our negative deltas.
	TMap<ERTSResourceType, int32> Cost;
	for (const TPair<ERTSResourceType, int32>& Pair : M_Settings.Tick.ResourceDeltas)
	{
		if (Pair.Value < 0)
		{
			Cost.Add(Pair.Key, FMath::Abs(Pair.Value));
		}
	}

	// 2) Ask PRM if we can pay this tick's cost.
	UPlayerResourceManager* const PRM = M_PlayerResourceManager.Get();

	const EPlayerError CanPay = PRM->GetCanPayForCost(Cost);
	if (CanPay != EPlayerError::Error_None)
	{
		// Cannot afford → skip this tick (no text/sfx).
		return;
	}

	// 3) Apply all deltas. If application fails, skip text/sfx.
	if (not TryApplyAllDeltasAtomic(PlayerId, M_Settings.Tick.ResourceDeltas))
	{
		return;
	}

	// 4) Visuals & SFX on success.
	ShowResourceTextAtOwner(M_Settings.Tick.ResourceDeltas);
	PlayTickSoundAtOwner();
}
