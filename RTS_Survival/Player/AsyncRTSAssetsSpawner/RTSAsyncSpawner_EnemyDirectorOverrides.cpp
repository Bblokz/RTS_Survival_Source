// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSAsyncSpawner.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerLoadout.h"

#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorPlayersSubsystem.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverrideSettings.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverridesDataAsset.h"
#include "RTS_Survival/Player/PlayerUnitVariantManager/PlayerUnitVariantManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

void ARTSAsyncSpawner::ApplyEnemyDirectorUnitOverrides(const EEnemyDirector EnemyDirector)
{
	if (bM_HasAppliedEnemyDirectorUnitOverrides)
	{
		return;
	}
	bM_HasAppliedEnemyDirectorUnitOverrides = true;

	const FEnemyDirectorUnitOverrides* const UnitOverrides =
		UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides(EnemyDirector);
	if (UnitOverrides == nullptr)
	{
		return;
	}

	ApplyEnemyDirectorUnitOverrides(*UnitOverrides);
}

void ARTSAsyncSpawner::ApplyEnemyDirectorUnitOverrides(const FEnemyDirectorUnitOverrides& UnitOverrides)
{
	TMap<FTrainingOption, TSoftClassPtr<AActor>> UnitClasses;
	UnitOverrides.CollectUnitClasses(UnitClasses);
	for (const TPair<FTrainingOption, TSoftClassPtr<AActor>>& UnitClass : UnitClasses)
	{
		ApplyTrainingOptionOverride(UnitClass.Key, UnitClass.Value);
	}
}

void ARTSAsyncSpawner::ApplyTrainingOptionOverride(
	const FTrainingOption& TrainingOption,
	const TSoftClassPtr<AActor>& UnitClass)
{
	TSoftClassPtr<AActor>* const ExistingUnitClass = M_TrainingOptionMap.Find(TrainingOption);
	if (ExistingUnitClass == nullptr)
	{
		return;
	}

	*ExistingUnitClass = UnitClass;
	M_DirectorOverriddenOptions.Add(TrainingOption);
}

TSoftClassPtr<AActor> ARTSAsyncSpawner::GetTrainingOptionClassForPlayer(
	const FTrainingOption& TrainingOption,
	const int32 Player) const
{
	if (const auto* Deck = FRTSPlayers::HasMatchRoles() ? FRTSOwnerLoadout::Find(this, Player) : nullptr)
	{
		if (const auto* const Chosen = Deck->Classes.Find(UPlayerUnitVariantManager::GetSpawnerKey(TrainingOption)))
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_LOBBY_PROFILE player %d gets variant %s"), Player, *Chosen->GetAssetName());
			return *Chosen;
		}
		return GetBaseTrainingOptionClass(TrainingOption);
	}
	const TSoftClassPtr<AActor>* const MappedClass = M_TrainingOptionMap.Find(TrainingOption);
	if (MappedClass == nullptr)
	{
		return TSoftClassPtr<AActor>();
	}

	const UWorld* const World = GetWorld();
	const UEnemyDirectorPlayersSubsystem* const DirectorPlayers = IsValid(World)
		                                                              ? World->GetSubsystem<
			                                                              UEnemyDirectorPlayersSubsystem>()
		                                                              : nullptr;
	if (not IsValid(DirectorPlayers))
	{
		return *MappedClass;
	}

	// Like the mission swap, a director only replaces a unit the spawner already knows.
	const TSoftClassPtr<AActor> DirectorClass = DirectorPlayers->FindPlayerDirectorUnitClass(Player, TrainingOption);
	return DirectorClass.IsNull() ? *MappedClass : DirectorClass;
}

bool ARTSAsyncSpawner::AsyncSpawnOptionForPlayer(
	const int32 Player,
	const FTrainingOption TrainingOption,
	const FVector& Location,
	TWeakObjectPtr<UObject> CallbackOwner,
	const int32 SpawnID,
	TFunction<void(const FTrainingOption&, AActor* SpawnedActor, const int32 ID)> OnSpawnedCallback,
	const FRotator& OptionalRotation,
	const int32 OwningPlayerOverride)
{
	if (not GetIsSpawnableTrainingOption(TrainingOption, TEXT("AsyncSpawnOptionForPlayer")))
	{
		return false;
	}

	return AsyncSpawnClassAtLocation(GetTrainingOptionClassForPlayer(TrainingOption, Player), TrainingOption, Location,
	                                 CallbackOwner, SpawnID, OnSpawnedCallback, OptionalRotation,
	                                 OwningPlayerOverride);
}
