// Copyright (C) Bas Blokzijl - All rights reserved.

// The last wave's extra heavy tank (USovietCounterattackSettings::LastWaveTank): it rides the last wave's train on its
// own flatcar, spawns as the exact class of the difficulty at the head of that train's group and keeps its own
// minimap marker until it dies.

#include "SovietCounterattackMission.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace SovietCounterattackLastWaveTankConstants
{
	constexpr float MarkerPollSeconds = 0.5f;
}

bool USovietCounterattackMission::LastWaveTank_PrepareForWave(const int32 WaveNumber)
{
	if (not IsValid(Settings))
	{
		return false;
	}
	const TSoftClassPtr<ATankMaster> TankClass = Settings->GetLastWaveTankClass(
		GetGameDifficulty().DifficultyLevel, WaveNumber, M_WaveCount);
	if (TankClass.IsNull())
	{
		return false;
	}
	M_LastWaveTank.TankClass = TankClass;
	M_LastWaveTank.bSpawnQueued = false;
	RTSFunctionLibrary::PrintString("Soviet counterattack: the last wave's train brings " + TankClass.GetAssetName());
	return true;
}

bool USovietCounterattackMission::LastWaveTank_QueueSpawn(ARTSAsyncSpawner* AsyncSpawner, const int32 GroupId,
                                                          const int32 SpawnKey, const FVector& Location,
                                                          const FRotator& Facing)
{
	M_LastWaveTank.bSpawnQueued = true;
	if (not IsValid(AsyncSpawner) || M_LastWaveTank.TankClass.IsNull())
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the last wave's tank has no "
			"class or no spawner; it does not come.");
		return false;
	}
	TWeakObjectPtr<USovietCounterattackMission> WeakThis(this);
	// Exact class (the Soviet variant), spawned for the AI player like the heavy wave's tanks.
	const bool bQueued = AsyncSpawner->AsyncSpawnClassAtLocation(
		TSoftClassPtr<AActor>(M_LastWaveTank.TankClass.ToSoftObjectPath()), FTrainingOption(), Location, this,
		SpawnKey,
		[WeakThis, GroupId, SpawnKey](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			// Marker first: a unit registered in the kill-the-remaining phase then gets no second icon.
			WeakThis->LastWaveTank_OnSpawned(SpawnedActor);
			WeakThis->OnGroundUnitSpawned(GroupId, SpawnKey, SpawnedActor);
		},
		Facing, RTSPlayers::FirstAIPlayer);
	if (not bQueued)
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + " could not queue the last "
			"wave's tank " + M_LastWaveTank.TankClass.ToString());
	}
	return bQueued;
}

void USovietCounterattackMission::LastWaveTank_OnSpawned(AActor* SpawnedActor)
{
	ATankMaster* const Tank = Cast<ATankMaster>(SpawnedActor);
	UWorld* const World = GetWorld();
	if (not IsValid(Tank) || World == nullptr || not IsValid(Settings))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the last wave's tank "
			+ M_LastWaveTank.TankClass.ToString() + " did not spawn as a tank.");
		return;
	}
	M_LastWaveTank.Tank = Tank;
	const FName MarkerId(*FString::Printf(TEXT("SovietCounterattackLastWaveTank_%u"), GetUniqueID()));
	M_LastWaveTank.MarkerId = AddCustomMiniMapIconAttachedToActor(
		MarkerId, Settings->LastWaveTank.MarkerIcon, Tank->GetActorLocation(), Tank, FRotator::ZeroRotator, true,
		FMinimapIconTextPayload());
	if (M_LastWaveTank.MarkerId.IsNone())
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_LastWaveTank.MarkerTimer, this,
	                                  &USovietCounterattackMission::LastWaveTank_PollMarker,
	                                  SovietCounterattackLastWaveTankConstants::MarkerPollSeconds, true);
}

void USovietCounterattackMission::LastWaveTank_PollMarker()
{
	if (not RTSFunctionLibrary::RTSIsValidWeak(M_LastWaveTank.Tank))
	{
		LastWaveTank_RemoveMarker();
	}
}

void USovietCounterattackMission::LastWaveTank_RemoveMarker()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_LastWaveTank.MarkerTimer);
	}
	if (not M_LastWaveTank.MarkerId.IsNone())
	{
		RemoveCustomMiniMapIcon(M_LastWaveTank.MarkerId);
	}
	M_LastWaveTank.MarkerId = NAME_None;
}

void USovietCounterattackMission::LastWaveTank_Clear()
{
	LastWaveTank_RemoveMarker();
	M_LastWaveTank = FSovietCounterattackLastWaveTankRuntime();
}

UStaticMesh* USovietCounterattackMission::LastWaveTank_GetCargoMesh(const int32 CargoIndex) const
{
	if (not IsValid(Settings))
	{
		return nullptr;
	}
	if (IsValid(Settings->LastWaveTank.CargoMesh))
	{
		return Settings->LastWaveTank.CargoMesh;
	}
	const TArray<TObjectPtr<UStaticMesh>>& Meshes = Settings->Train.CargoTankMeshes;
	return Meshes.IsEmpty() ? nullptr : Meshes[CargoIndex % Meshes.Num()].Get();
}
