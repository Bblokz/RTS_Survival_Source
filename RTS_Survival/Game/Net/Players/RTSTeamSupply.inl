void ASupplyPoint::OnTruckLoadingFinished()
{
	StopProgressBar();
	if (RTSWorldEvent::IsHost(GetWorld()))
	{
		FRTSNetEventNotes::NoteOneShot(ERTSNetOneShot::LoadingStarted, this, GetActorLocation(), 3);
	}
	BP_OnTruckLoadingFinished(true);
	OnTruckLoadingFinishedNative.Broadcast(true);
	USupplyTruckComponent* LoadedTruck = M_ParkedTruck.Get();
	M_ParkedTruck.Reset();
	auto* Logistics = FRTSPlayers::HasMatchRoles() ? USupplyPointSubsystem::Get(this) : nullptr;
	if (SupplyPointSettings.bRepeatSupplyRuns || (Logistics && IsValid(LoadedTruck)
		&& Logistics->NeedsPartnerLoad(this, LoadedTruck->GetTruckOwningPlayer())))
	{
		StartPreparingSupplies();
	}
	else
	{
		SetSupplyPointState(ESupplyPointState::Inactive);
	}
	if (IsValid(LoadedTruck))
	{
		LoadedTruck->OnLoadingFinished(SupplyPointSettings.SuppliesPerTrip);
	}
}
