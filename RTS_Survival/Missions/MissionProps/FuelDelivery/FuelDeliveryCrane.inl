void UFuelDeliveryDepotComponent::BeginPlay_SpawnCrane()
{
	UWorld* const World = GetWorld();
	UClass* const LoadedCraneClass = CraneClass.LoadSynchronous();
	if (World == nullptr || LoadedCraneClass == nullptr)
	{
		RTSFunctionLibrary::ReportError("FuelDeliveryDepot on " + GetNameSafe(GetOwner())
			+ " has no crane class; trucks will turn back without unloading.");
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform CraneTransform(FRotator(0.f, M_CraneNode->GetComponentRotation().Yaw, 0.f),
	                                M_CraneNode->GetComponentLocation());
	auto* const SpawnedCrane = World->SpawnActor<AMissionFuelCrane>(LoadedCraneClass, CraneTransform, SpawnParameters);
	M_Crane = SpawnedCrane;
	if (not IsValid(SpawnedCrane))
	{
		RTSFunctionLibrary::ReportError("FuelDeliveryDepot on " + GetNameSafe(GetOwner())
			+ " could not spawn its crane.");
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(World))
	{
		SpawnedCrane->SetReplicates(true);
		SpawnedCrane->SetReplicateMovement(true);
	}
	bM_HasSpawnedCrane = true;
	M_CraneEmptiedHandle = SpawnedCrane->OnTruckCargoEmptied.AddUObject(
		this, &UFuelDeliveryDepotComponent::OnCraneEmptiedTruck);
}
