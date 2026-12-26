AActor* ARTSAsyncSpawner::AttemptSpawnTrainedAsset(
	const FSoftObjectPath& AssetPath,
	const UTrainerComponent& TrainerComponent) const
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return nullptr;
	}
	// A client trains no unit of its own: the trainer is told that the spawn failed.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return nullptr;
	}
	// Resolve the loaded asset, attempts to find the object in memory
	UObject* LoadedAsset = AssetPath.ResolveObject();
	if (not LoadedAsset)
	{
		return nullptr;
	}
	// Cast the loaded asset to a UClass to obtain actor class
	UClass* AssetClass = Cast<UClass>(LoadedAsset);
	if (not AssetClass)
	{
		return nullptr;
	}
	// Deferred, so the unit is hidden and without collision before it exists in the world: a unit spawned with
	// collision gets its begin-overlaps (mission trigger areas) in the spawn call itself.
	const FTransform PreSpawnTransform = GetTrainedUnitPreSpawnTransform(TrainerComponent);
	const bool bIsForRailPlayer = ShieldRailPlayerStart::GetPlaysShieldRails(this)
		&& FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(TrainerComponent.GetOwner()));
	if (FRTSPlayers::HasMatchRoles() || bIsForRailPlayer)
	{
		const int32 TrainerPlayer = FRTSPlayers::GetOwningPlayerOfActor(TrainerComponent.GetOwner());
		if (not FRTSPlayers::IsHumanPlayer(TrainerPlayer) && not FRTSPlayers::IsValidAIPlayer(TrainerPlayer))
		{
			return nullptr;
		}
		return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, AssetClass, PreSpawnTransform, uint8(TrainerPlayer),
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Unit)
			{
				HoldTrainedActorHiddenBeforeSpawnFinishes(Unit);
			});
	}
	AActor* SpawnedActor = World->SpawnActorDeferred<AActor>(
		AssetClass, PreSpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(SpawnedActor))
	{
		return nullptr;
	}
	HoldTrainedActorHiddenBeforeSpawnFinishes(*SpawnedActor);
	SpawnedActor->FinishSpawning(PreSpawnTransform);
	if (not IsValid(SpawnedActor))
	{
		return nullptr;
	}
	if (APawn* SpawnedPawn = Cast<APawn>(SpawnedActor))
	{
		SpawnedPawn->SpawnDefaultController();
	}
	return SpawnedActor;
}
