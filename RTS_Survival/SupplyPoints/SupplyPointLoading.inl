void ASupplyPoint::StartLoadingTruck()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (World == nullptr or not M_ParkedTruck.IsValid())
	{
		return;
	}
	SetSupplyPointState(ESupplyPointState::LoadingTruck);
	const float Duration = SupplyPointSettings.TruckLoadingTime;
	M_ParkedTruck->OnLoadingStarted(Duration);
	if ((FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld())) && IsValid(M_ParkedTruck->GetTruck()))
	{
		FRTSNetEventNotes::NoteOneShot(ERTSNetOneShot::LoadingStarted, this, M_ParkedTruck->GetTruck()->GetActorLocation(), 2);
	}
	BP_OnTruckLoadingStarted(M_ParkedTruck->GetTruck(), Duration, SupplyPointSettings.SuppliesPerTrip);
	OnTruckLoadingStartedNative.Broadcast(M_ParkedTruck->GetTruck(), Duration, SupplyPointSettings.SuppliesPerTrip);
	if (Duration <= 0.f)
	{
		OnTruckLoadingFinished();
		return;
	}
	StartProgressBar(Duration, NSLOCTEXT("SupplyPoint", "LoadingTruck", "Loading"));
	TWeakObjectPtr<ASupplyPoint> WeakThis(this);
	World->GetTimerManager().SetTimer(M_SupplyTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->OnTruckLoadingFinished();
		}
	}), Duration, false);
}
