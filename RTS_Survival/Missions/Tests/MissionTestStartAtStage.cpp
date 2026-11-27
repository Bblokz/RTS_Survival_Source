// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MissionTestStartAtStage.h"

#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "GameFramework/DamageType.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/MissionClasses/SecureBaseMission/SecureBaseMission.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.h"
#include "RTS_Survival/Missions/PlayerAirDrop/BuildingFreeDropSpots.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace MissionTestStartAtStageConstants
{
	// Far above any health in the game: the target dies through its normal damage path (wreck, collapse).
	constexpr float KillDamage = 1.0e7f;
	constexpr float WarningSeconds = 12.f;
	// Vehicles keep this far from buildings.
	constexpr float VehicleBuildingClearance = 500.f;
}

AMissionTestStartAtStage::AMissionTestStartAtStage()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetHidden(true);
	SetCanBeDamaged(false);
}

void AMissionTestStartAtStage::PrepareWorldForStartMission(const TArray<UMissionBase*>& SkippedMissions)
{
	bM_HasApplied = true;
	ShowTestStartWarning();
	if (bKillSkippedSecureBaseTargets)
	{
		KillSecureBaseTargets(SkippedMissions);
	}
	KillActorsAtSpots();
	if (bRemoveEnemyUnits)
	{
		RemoveEnemyUnits();
	}
	if (bSpawnDeployedPlayerHQ)
	{
		SpawnDeployedPlayerHQ();
	}
	SpawnPlayerVehicles();
}

void AMissionTestStartAtStage::OnStartMissionActivated(UMissionBase* StartMission)
{
	USovietCounterattackMission* Counterattack = Cast<USovietCounterattackMission>(StartMission);
	UWorld* World = GetWorld();
	if (not bSkipCounterattackPreparation || not IsValid(Counterattack) || not IsValid(World))
	{
		return;
	}
	// Next tick: the mission has finished its own start (intro, timer) by then.
	TWeakObjectPtr<USovietCounterattackMission> WeakCounterattack(Counterattack);
	World->GetTimerManager().SetTimerForNextTick([WeakCounterattack]()
	{
		if (WeakCounterattack.IsValid())
		{
			WeakCounterattack->SkipPreparation();
		}
	});
}

void AMissionTestStartAtStage::ShowTestStartWarning() const
{
	const FString StartName = StartAtMissionClass ? StartAtMissionClass->GetName() : FString(TEXT("none"));
	const FString Message = FString::Printf(TEXT("TEST START (%s): map started at %s; earlier stages skipped. "
		"Remove this actor before shipping."), *GetName(), *StartName);
	RTSFunctionLibrary::ReportWarning(Message);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, MissionTestStartAtStageConstants::WarningSeconds, FColor::Orange,
		                                 Message);
	}
}

void AMissionTestStartAtStage::KillSecureBaseTargets(const TArray<UMissionBase*>& SkippedMissions)
{
	for (UMissionBase* Mission : SkippedMissions)
	{
		const USecureBaseMission* SecureBase = Cast<USecureBaseMission>(Mission);
		if (not IsValid(SecureBase))
		{
			continue;
		}
		for (AActor* Target : SecureBase->FindTargetsInWorld())
		{
			M_KilledActorCount += KillThroughDamage(Target) ? 1 : 0;
		}
	}
}

void AMissionTestStartAtStage::KillActorsAtSpots()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	for (const FMissionTestKillSpot& Spot : KillSpots)
	{
		if (not Spot.ActorClass)
		{
			continue;
		}
		for (TActorIterator<AActor> It(World, Spot.ActorClass); It; ++It)
		{
			if (FVector::Dist2D(It->GetActorLocation(), Spot.Location) <= Spot.Radius)
			{
				M_KilledActorCount += KillThroughDamage(*It) ? 1 : 0;
			}
		}
	}
}

void AMissionTestStartAtStage::RemoveEnemyUnits()
{
	UWorld* World = GetWorld();
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(World) || not IsValid(UnitManager))
	{
		return;
	}
	// Copied first: removing a unit edits the registry being read.
	TArray<AActor*> UnitsToRemove;
	TSet<ASquadController*> SquadsToRemove;
	for (int32 Player = RTSPlayers::FirstAIPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		for (ATankMaster* Tank : UnitManager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
		{
			UnitsToRemove.Add(Tank);
		}
		for (ASquadUnit* Soldier : UnitManager->GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)))
		{
			UnitsToRemove.Add(Soldier);
			if (IsValid(Soldier) && IsValid(Soldier->GetSquadControllerChecked()))
			{
				SquadsToRemove.Add(Soldier->GetSquadControllerChecked());
			}
		}
	}
	for (TActorIterator<AAircraftMaster> It(World); It; ++It)
	{
		const URTSComponent* RTSComponent = It->FindComponentByClass<URTSComponent>();
		if (IsValid(RTSComponent) && FRTSPlayers::IsAIPlayer(RTSComponent->GetOwningPlayer()))
		{
			UnitsToRemove.Add(*It);
		}
	}
	// Soldiers before their squads, as AConvoy despawns them.
	for (AActor* Unit : UnitsToRemove)
	{
		M_RemovedEnemyUnitCount += RemoveUnitSilently(Unit) ? 1 : 0;
	}
	for (ASquadController* Squad : SquadsToRemove)
	{
		if (IsValid(Squad))
		{
			Squad->Destroy();
		}
	}
	RTSFunctionLibrary::PrintString(FString::Printf(TEXT("TEST START: removed %d enemy units and %d squads."),
	                                                M_RemovedEnemyUnitCount, SquadsToRemove.Num()));
}

void AMissionTestStartAtStage::SpawnDeployedPlayerHQ()
{
	UWorld* World = GetWorld();
	ACPPController* PlayerController = FRTS_Statics::GetRTSController(this);
	const ARTSAsyncSpawner* AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(World) || not IsValid(PlayerController) || not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("TEST START: no world, player controller or async spawner; no HQ spawned.");
		return;
	}
	const FTrainingOption HQOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerHq));
	UClass* HQClass = AsyncSpawner->GetTrainingOptionClass(HQOption).LoadSynchronous();
	if (not IsValid(HQClass) || not HQClass->IsChildOf(ANomadicVehicle::StaticClass()))
	{
		RTSFunctionLibrary::ReportError("TEST START: the async spawner has no nomadic class for the German HQ.");
		return;
	}
	const FTransform SpawnTransform(HQRotation, HQLocation);
	ANomadicVehicle* HQ = World->SpawnActorDeferred<ANomadicVehicle>(
		HQClass, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(HQ))
	{
		RTSFunctionLibrary::ReportError("TEST START: the HQ did not spawn.");
		return;
	}
	// Protected on the nomadic; set through reflection as the resource drop test does.
	const FBoolProperty* StartAsBuildingProperty = FindFProperty<FBoolProperty>(
		ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding"));
	if (StartAsBuildingProperty == nullptr)
	{
		RTSFunctionLibrary::ReportError("TEST START: ANomadicVehicle::bStartAsConvertedToBuilding not found; the HQ "
			"spawns as a truck.");
	}
	else
	{
		StartAsBuildingProperty->SetPropertyValue_InContainer(HQ, true);
	}
	HQ->FinishSpawning(SpawnTransform);
	M_SpawnedHQ = HQ;
	PlayerController->RegisterPlayerHQ(HQ);
	PlayerController->MissionOnHqSpawned(HQResourceBonus);
	if (bMoveCameraToHQ)
	{
		MoveCameraToHQ();
	}
}

void AMissionTestStartAtStage::SpawnPlayerVehicles()
{
	const bool bStrikeDivision = FRTS_Statics::GetPlayerFaction(this) == ERTSFaction::GerStrikeDivision;
	const TArray<TSoftClassPtr<ATankMaster>>& Vehicles = bStrikeDivision
		                                                     ? StrikeDivisionVehicles
		                                                     : OtherFactionVehicles;
	ARTSAsyncSpawner* AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (Vehicles.IsEmpty() || not IsValid(AsyncSpawner))
	{
		return;
	}
	const TArray<FVector> Spots = PickVehicleSpots(Vehicles.Num());
	const FRotator Rotation(0.f, VehicleYaw, 0.f);
	for (int32 VehicleIndex = 0; VehicleIndex < Vehicles.Num() && VehicleIndex < Spots.Num(); ++VehicleIndex)
	{
		AsyncSpawner->AsyncSpawnClassAtLocation(
			TSoftClassPtr<AActor>(Vehicles[VehicleIndex].ToSoftObjectPath()), FTrainingOption(), Spots[VehicleIndex],
			this, VehicleIndex,
			[WeakThis = TWeakObjectPtr<AMissionTestStartAtStage>(this)](
			const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnIndex)
			{
				if (WeakThis.IsValid())
				{
					WeakThis->OnVehicleSpawned(SpawnedActor, SpawnIndex);
				}
			}, Rotation);
		++M_RequestedVehicleCount;
	}
	RTSFunctionLibrary::PrintString(FString::Printf(TEXT("TEST START: spawning %d player vehicles (%s)."),
	                                                FMath::Min(Vehicles.Num(), Spots.Num()),
	                                                bStrikeDivision ? TEXT("Strike Division") : TEXT("other faction")));
}

TArray<FVector> AMissionTestStartAtStage::PickVehicleSpots(const int32 Count) const
{
	TArray<FVector> Spots;
	for (int32 SpotIndex = 0; SpotIndex < Count; ++SpotIndex)
	{
		const auto GetIsFarFromOtherVehicles = [&Spots, this](const FVector& Candidate)
		{
			return not Spots.ContainsByPredicate([&Candidate, this](const FVector& Taken)
			{
				return FVector::Dist2D(Candidate, Taken) < VehicleSpacing;
			});
		};
		FVector Spot;
		if (not FBuildingFreeDropSpots::FindBuildingFreeSpot(this, VehicleSpawnCentre,
		                                                     MissionTestStartAtStageConstants::VehicleBuildingClearance,
		                                                     GetIsFarFromOtherVehicles, Spot))
		{
			RTSFunctionLibrary::ReportError("TEST START: no free spot left for a player vehicle near the spawn centre.");
			break;
		}
		Spots.Add(Spot);
	}
	return Spots;
}

void AMissionTestStartAtStage::MoveCameraToHQ() const
{
	ACameraPawn* CameraPawn = FRTS_Statics::GetPlayerCameraPawn(this);
	if (not IsValid(CameraPawn))
	{
		return;
	}
	const FVector Current = CameraPawn->GetActorLocation();
	CameraPawn->SetActorLocation(FVector(HQLocation.X, HQLocation.Y, Current.Z));
}

bool AMissionTestStartAtStage::KillThroughDamage(AActor* Actor)
{
	if (not IsValid(Actor) || not Actor->IsUnitAlive())
	{
		return false;
	}
	UGameplayStatics::ApplyDamage(Actor, MissionTestStartAtStageConstants::KillDamage, nullptr, nullptr,
	                              UDamageType::StaticClass());
	return true;
}

bool AMissionTestStartAtStage::RemoveUnitSilently(AActor* Unit)
{
	if (not IsValid(Unit) || not Unit->IsUnitAlive())
	{
		return false;
	}
	if (const URTSComponent* RTSComponent = Unit->FindComponentByClass<URTSComponent>())
	{
		RTSComponent->DeregisterFromGameState();
	}
	Unit->Destroy();
	return true;
}

void AMissionTestStartAtStage::OnVehicleSpawned(AActor* SpawnedActor, const int32 SpawnIndex)
{
	if (not IsValid(SpawnedActor))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("TEST START: player vehicle %d did not spawn."),
		                                                SpawnIndex));
		return;
	}
	M_SpawnedVehicles.Add(SpawnedActor);
}

TArray<AActor*> AMissionTestStartAtStage::GetSpawnedVehicles() const
{
	TArray<AActor*> Vehicles;
	for (const TWeakObjectPtr<AActor>& Vehicle : M_SpawnedVehicles)
	{
		if (Vehicle.IsValid())
		{
			Vehicles.Add(Vehicle.Get());
		}
	}
	return Vehicles;
}
