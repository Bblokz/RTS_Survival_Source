// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMissionSubsystem.h"

#include "Algo/Count.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseHQMission/DontLoseHQMission.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/TrainingRestriction/MissionTrainingRestrictionSubsystem.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "TimerManager.h"
#include "WorldBuilderEnemyController.h"
#include "WorldBuilderEnemySpawners.h"
#include "WorldBuilderObjectiveMission.h"
#include "WorldBuilderTriggerEffects.h"
#include "WorldBuilderUnitRules.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMission"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderMission, Log, All);

namespace WorldBuilderMissionPrivate
{
	constexpr uint8 HumanPlayer = 1;
	// More would slow the game down when a player leaves endless waves alone.
	constexpr int32 MaxLivingWaveUnits = 200;
	// Air drops cost no supply; above this many living squads and vehicles of the enemy a drop is skipped.
	constexpr int32 MaxEnemyUnitsForDrop = 200;
	constexpr float SecondsPerMinute = 60.f;
	// A timer without a delay does not fire.
	constexpr float ShortestDelaySeconds = 0.1f;
	constexpr float StartCheckSeconds = 0.5f;
	// Units load in a few seconds; after this long something is wrong and the others should not wait for it.
	constexpr double LongestWaitSeconds = 60.0;
	constexpr float JudgeSeconds = 0.5f;
	// The last explosion plays before the end screen covers it.
	constexpr float EndDelaySeconds = 4.f;
	constexpr double UnitLiftCm = 50.0;
}

bool UWorldBuilderMissionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UWorldBuilderMissionSubsystem::StartMission(const TSharedRef<FWorldBuilderDocument>& Document,
                                                 UWorldBuilderTerrain& Terrain)
{
	M_Document = Document;
	M_Terrain = &Terrain;
	RemoveAbsentGroups();
	if (Document->GetHasEnemyBase())
	{
		SpawnBaseController();
	}
	else
	{
		SpawnEnemyController();
	}
	AddMissions();
}

void UWorldBuilderMissionSubsystem::StartCoopMission(const TSharedRef<FWorldBuilderDocument>& Document,
                                                     UWorldBuilderTerrain& Terrain)
{
	bM_IsCoop = true;
	M_Document = Document;
	M_Terrain = &Terrain;
	RemoveAbsentGroups();
	SpawnBaseController();
	StartForcesTimer();
}

void UWorldBuilderMissionSubsystem::RemoveAbsentGroups() const
{
	const URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	const ERTSGameDifficulty Difficulty = IsValid(GameInstance) ? GameInstance->GetSelectedGameDifficulty().DifficultyLevel
	                                                            : ERTSGameDifficulty::Normal;
	const int32 Removed = M_Document->Mission.Groups.RemoveAll([Difficulty](const FWorldBuilderGroup& Group)
	{
		return not Group.GetComesAt(Difficulty);
	});
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION difficulty %d keeps %d groups away"),
	       static_cast<int32>(Difficulty), Removed);
}

void UWorldBuilderMissionSubsystem::ApplyPlayerRules() const
{
	const FWorldBuilderPlayerRules& Rules = M_Document->Mission.PlayerRules;
	UMissionTrainingRestrictionSubsystem* const Restrictions =
		GetWorld()->GetSubsystem<UMissionTrainingRestrictionSubsystem>();
	if (Rules.BlockedKinds == 0 || not IsValid(Restrictions))
	{
		return;
	}
	Restrictions->RestrictTo(WorldBuilderUnitRules::ListAllowed(Rules));
}

int32 UWorldBuilderMissionSubsystem::GetEnemyPlayer() const
{
	return bM_IsCoop ? static_cast<int32>(FRTSMatchSlots::Soviet) : RTSPlayers::FirstAIPlayer;
}

void UWorldBuilderMissionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (GetIsMissionRunning())
	{
		StartForcesTimer();
	}
}

void UWorldBuilderMissionSubsystem::StartForcesTimer()
{
	constexpr bool bLoops = true;
	GetWorld()->GetTimerManager().SetTimer(M_StartTimerHandle, this, &UWorldBuilderMissionSubsystem::TrySpawnForces,
	                                       WorldBuilderMissionPrivate::StartCheckSeconds, bLoops);
}

void UWorldBuilderMissionSubsystem::SpawnEnemyController() const
{
	// Aircraft of the enemy come from the side of its controller: across the map from the player.
	const TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	const FVector2D Position = Starts.IsEmpty() ? FVector2D::ZeroVector : -Starts[0].Position;
	const FVector Location(Position, M_Terrain->GetGroundZ(FVector(Position, 0.0)) + WorldBuilderMissionPrivate::UnitLiftCm);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (not IsValid(GetWorld()->SpawnActor<AWorldBuilderEnemyController>(Location, FRotator::ZeroRotator, SpawnParameters)))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: could not spawn the enemy controller."));
	}
}

void UWorldBuilderMissionSubsystem::SpawnBaseController() const
{
	const int32 EnemyStart = GetEnemyPlayer() - 1;
	const TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	if (not Starts.IsValidIndex(EnemyStart))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: the enemy base has no start position."));
		SpawnEnemyController();
		return;
	}
	const FVector2D& Position = Starts[EnemyStart].Position;
	const FVector Ground(Position, M_Terrain->GetGroundZ(FVector(Position, 0.0)));
	const FTransform Transform(FRotator(0.0, Starts[EnemyStart].Yaw, 0.0),
	                           Ground + FVector(0.0, 0.0, WorldBuilderMissionPrivate::UnitLiftCm));
	AWorldBuilderBaseController* const Controller = GetWorld()->SpawnActorDeferred<AWorldBuilderBaseController>(
		AWorldBuilderBaseController::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: could not spawn the controller of the enemy base."));
		return;
	}
	Controller->InitFromSettings(M_Document->Mission.EnemyAI, GetEnemyPlayer());
	Controller->FinishSpawning(Transform);
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION enemy base at (%.0f, %.0f)"), Ground.X, Ground.Y);
}

void UWorldBuilderMissionSubsystem::AddMissions()
{
	const TActorIterator<AMissionManager> Manager(GetWorld());
	if (not Manager)
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: the level has no mission manager."));
		return;
	}
	const FWorldBuilderPlayerRules& Rules = M_Document->Mission.PlayerRules;
	if (Rules.bSetsResources)
	{
		Manager->M_MissionStartingResources = {Rules.Radixite, Rules.Metal, Rules.VehicleParts};
	}
	// The manager starts these as soon as the game's interface is ready.
	const FWorldBuilderMission& Map = M_Document->Mission;
	for (int32 Index = 0; Index < Map.Objectives.Num(); ++Index)
	{
		const FWorldBuilderObjective& Objective = Map.Objectives[Index];
		UWorldBuilderObjectiveMission* const Mission = NewObject<UWorldBuilderObjectiveMission>(*Manager);
		Mission->InitObjective(FText::FromString(Objective.Title),
		                       WorldBuilderObjectiveTexts::GetRule(Objective, Map));
		M_Objectives.Add(Mission);
		if (not WorldBuilderTriggers::GetIsObjectiveHeld(Map, Index))
		{
			Manager->Missions.Add(Mission);
		}
	}
	UDontLoseHQMission* const KeepHQ = NewObject<UDontLoseHQMission>(*Manager);
	KeepHQ->bHideObjectivePlate = true;
	Manager->Missions.Add(KeepHQ);
	M_KeepHQ = KeepHQ;
}

// ---------------------------------------------------------------------------------------------------------- Forces

void UWorldBuilderMissionSubsystem::TrySpawnForces()
{
	if (bM_HasRequestedForces)
	{
		TryStartObjectives();
		return;
	}
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not IsValid(Spawner) || not IsValid(Catalog))
	{
		return;
	}
	bM_HasRequestedForces = true;
	M_ForcesRequestedSeconds = GetWorld()->GetTimeSeconds();
	ApplyPlayerRules();
	AddWaveSupply();
	SpawnBuildings(*Catalog);
	for (const FWorldBuilderGroup& Group : M_Document->Mission.Groups)
	{
		switch (Group.Type)
		{
		case EWorldBuilderGroupType::Guard:
			SpawnGuards(Group, *Catalog, *Spawner);
			break;
		case EWorldBuilderGroupType::Patrol:
			SpawnWaves(Group, *Catalog);
			break;
		default:
			// StartTimedGroups sends the others.
			break;
		}
	}
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION forces requested groups=%d waiting for %d"),
	       M_Document->Mission.Groups.Num(), M_PendingSpawns.Num());
}

void UWorldBuilderMissionSubsystem::AddWaveSupply() const
{
	const UEnemyControllerSubsystem* const Registry = GetWorld()->GetSubsystem<UEnemyControllerSubsystem>();
	AEnemyController* const Controller = IsValid(Registry)
		                                     ? Registry->GetEnemyControllerForPlayer(GetEnemyPlayer())
		                                     : nullptr;
	if (not IsValid(Controller))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: no enemy controller to give the waves their supply."));
		return;
	}
	int32 Supply = WorldBuilderMissionPrivate::MaxLivingWaveUnits;
	for (const FWorldBuilderGroup& Group : M_Document->Mission.Groups)
	{
		Supply += Group.Type == EWorldBuilderGroupType::Patrol ? Group.GetUnitCount() : 0;
	}
	Controller->SetEnemyWaveSupply(Supply);
}

void UWorldBuilderMissionSubsystem::SpawnBuildings(const UWorldBuilderCatalog& Catalog)
{
	for (const FWorldBuilderObject& Object : M_Document->Objects)
	{
		const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
		if (not Entry || not Entry->GetIsEnemyBuilding())
		{
			continue;
		}
		// In co-op the host has them; both people lose when one falls.
		const int32 Owner = M_Document->Mission.GetIsProtected(Object.Key) ? WorldBuilderMissionPrivate::HumanPlayer
		                                                                   : GetEnemyPlayer();
		AActor* const Building = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), Entry->ActorClass.LoadSynchronous(),
			WorldBuilderPlacement::GetObjectTransform(*M_Terrain, *Entry, Object), Owner);
		if (not IsValid(Building))
		{
			RTSFunctionLibrary::ReportError(TEXT("Custom mission: could not spawn building ") + Object.CatalogId.ToString());
			continue;
		}
		M_Actors.FindOrAdd(Object.Key).Add(Building);
	}
}

FVector UWorldBuilderMissionSubsystem::GetStandingPlace(const FVector2D& Position) const
{
	const FVector Ground(Position, M_Terrain->GetGroundZ(FVector(Position, 0.0)));
	return EnemyPlacement::ProjectToNavigationIfPossible(GetWorld(), Ground)
		+ FVector(0.0, 0.0, WorldBuilderMissionPrivate::UnitLiftCm);
}

void UWorldBuilderMissionSubsystem::SpawnGuards(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog,
                                                ARTSAsyncSpawner& Spawner)
{
	int32 PlaceIndex = 0;
	for (const FWorldBuilderUnits& Kind : Group.Units)
	{
		const FWorldBuilderUnitEntry* const Unit = Catalog.FindUnit(Kind.UnitId);
		for (int32 Index = 0; Unit && Index < Kind.Count; ++Index)
		{
			const FVector2D Offset(EnemyPlacement::GetRingSpreadOffset(PlaceIndex++));
			const int32 SpawnId = AddPendingSpawn(Group.Key);
			const auto OnSpawned = [this](const FTrainingOption&, AActor* SpawnedActor, const int32 Id)
			{
				FinishPendingSpawn(Id, {SpawnedActor});
			};
			const bool bIsRequested = Spawner.AsyncSpawnOptionAtLocation(
				Unit->Unit.ToTrainingOption(), GetStandingPlace(Group.Position + Offset), this, SpawnId, OnSpawned,
				FRotator(0.0, Group.Yaw, 0.0), GetEnemyPlayer());
			if (not bIsRequested)
			{
				FinishPendingSpawn(SpawnId, {});
			}
		}
	}
}

void UWorldBuilderMissionSubsystem::SpawnWaves(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog)
{
	const FTransform Transform(FRotator::ZeroRotator, GetStandingPlace(Group.Position));
	TArray<FVector> RouteOffsets;
	for (const FWorldBuilderStop& Stop : Group.Route)
	{
		RouteOffsets.Add(GetStandingPlace(Stop.Position) - Transform.GetLocation());
	}
	if (RouteOffsets.IsEmpty())
	{
		// An attack straight at the player's base still needs a first point.
		RouteOffsets.Add(FVector::ZeroVector);
	}
	AWorldBuilderWaveSpawner* const Spawner = GetWorld()->SpawnActorDeferred<AWorldBuilderWaveSpawner>(
		AWorldBuilderWaveSpawner::StaticClass(), Transform);
	if (not IsValid(Spawner))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: could not spawn a wave spawner."));
		return;
	}
	Spawner->InitFromGroup(Group, Catalog, RouteOffsets);
	if (Group.Type == EWorldBuilderGroupType::Patrol)
	{
		M_PatrolSpawnIds.Add(Spawner, AddPendingSpawn(Group.Key));
		Spawner->OnWaveUnitsSpawned.AddDynamic(this, &UWorldBuilderMissionSubsystem::HandlePatrolSpawned);
		Spawner->OnSpawnerFinished.AddDynamic(this, &UWorldBuilderMissionSubsystem::HandlePatrolFinished);
	}
	else
	{
		M_WaveKeys.Add(Spawner, Group.Key);
		Spawner->OnWaveUnitsSpawned.AddDynamic(this, &UWorldBuilderMissionSubsystem::HandleWaveSpawned);
	}
	Spawner->FinishSpawning(Transform);
}

void UWorldBuilderMissionSubsystem::SpawnAirDrop(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog)
{
	const FTransform Transform(FRotator::ZeroRotator, GetStandingPlace(Group.Position));
	AWorldBuilderAirDrop* const AirDrop = GetWorld()->SpawnActorDeferred<AWorldBuilderAirDrop>(
		AWorldBuilderAirDrop::StaticClass(), Transform);
	if (not IsValid(AirDrop))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: could not spawn an air drop."));
		return;
	}
	AirDrop->InitFromGroup(Group, Catalog);
	AirDrop->SetDestroyWhenFinished(true);
	AirDrop->OnUnitDelivered.AddUObject(this, &UWorldBuilderMissionSubsystem::HandleAirDropLanded, Group.Key);
	AirDrop->FinishSpawning(Transform);
}

void UWorldBuilderMissionSubsystem::StartTimedGroups()
{
	for (const FWorldBuilderGroup& Group : M_Document->Mission.Groups)
	{
		if (Group.GetHasTiming() && not WorldBuilderTriggers::GetIsForceHeld(M_Document->Mission, Group.Key))
		{
			StartTimedGroup(Group);
		}
	}
}

void UWorldBuilderMissionSubsystem::StartTimedGroup(const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderMissionPrivate;
	constexpr bool bLoops = true;
	const float Interval = FMath::Max(Group.IntervalMinutes, WorldBuilderMissionLimits::MinIntervalMinutes) * SecondsPerMinute;
	const float FirstDelay = FMath::Max(Group.FirstMinutes * SecondsPerMinute, ShortestDelaySeconds);
	GetWorld()->GetTimerManager().SetTimer(M_SendTimerHandles.FindOrAdd(Group.Key),
	                                       FTimerDelegate::CreateUObject(
		                                       this, &UWorldBuilderMissionSubsystem::SendTimedGroup, Group.Key),
	                                       Interval, bLoops, FirstDelay);
}

void UWorldBuilderMissionSubsystem::SendTimedGroup(const int32 Key)
{
	const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(Key);
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not Group || not IsValid(Catalog))
	{
		return;
	}
	const bool bIsAirDrop = Group->Type == EWorldBuilderGroupType::AirDrop;
	if (bIsAirDrop && CountEnemyUnits() >= WorldBuilderMissionPrivate::MaxEnemyUnitsForDrop)
	{
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION air drop of group %d waits: too many units"), Key);
		return;
	}
	int32& Sent = M_SentCounts.FindOrAdd(Key);
	++Sent;
	if (Group->Repeats > 0 && Sent >= Group->Repeats)
	{
		GetWorld()->GetTimerManager().ClearTimer(M_SendTimerHandles.FindOrAdd(Key));
	}
	if (bIsAirDrop)
	{
		SpawnAirDrop(*Group, *Catalog);
		return;
	}
	SpawnWaves(*Group, *Catalog);
}

int32 UWorldBuilderMissionSubsystem::CountEnemyUnits() const
{
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Units))
	{
		return 0;
	}
	const uint8 Enemy = static_cast<uint8>(GetEnemyPlayer());
	TSet<const ASquadController*> Squads;
	for (const ASquadUnit* const Soldier : Units->GetSquadUnitsOfPlayer(Enemy))
	{
		Squads.Add(Soldier->GetSquadControllerChecked());
	}
	return Squads.Num() + Units->GetPlayerTanks(Enemy).Num();
}

int32 UWorldBuilderMissionSubsystem::AddPendingSpawn(const int32 Key)
{
	M_PendingSpawns.Add(++M_LastSpawnId, Key);
	return M_LastSpawnId;
}

void UWorldBuilderMissionSubsystem::FinishPendingSpawn(const int32 SpawnId, const TArray<AActor*>& Actors)
{
	int32 Key = INDEX_NONE;
	if (not M_PendingSpawns.RemoveAndCopyValue(SpawnId, Key))
	{
		return;
	}
	for (AActor* const Actor : Actors)
	{
		if (IsValid(Actor))
		{
			M_Actors.FindOrAdd(Key).Add(Actor);
			continue;
		}
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a unit of the map could not be spawned."));
	}
}

void UWorldBuilderMissionSubsystem::HandlePatrolSpawned(AEnemyWaveSpawner* Spawner, const TArray<AActor*>& Units)
{
	if (const int32* const SpawnId = M_PatrolSpawnIds.Find(Spawner))
	{
		FinishPendingSpawn(*SpawnId, Units);
	}
}

void UWorldBuilderMissionSubsystem::HandleWaveSpawned(AEnemyWaveSpawner* Spawner, const TArray<AActor*>& Units)
{
	const int32* const Key = M_WaveKeys.Find(Spawner);
	if (not Key)
	{
		return;
	}
	M_Actors.FindOrAdd(*Key).Append(Units);
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION wave of group %d came with %d units"), *Key, Units.Num());
}

void UWorldBuilderMissionSubsystem::HandleAirDropLanded(AEnemyAirDrop* AirDrop, AActor* Unit, const int32 Key)
{
	M_Actors.FindOrAdd(Key).Add(Unit);
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION air drop of group %d landed %s"), Key, *GetNameSafe(Unit));
}

int32 UWorldBuilderMissionSubsystem::CountArrived(const int32 Key) const
{
	const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Actors.Find(Key);
	return Arrived ? Arrived->Num() : 0;
}

void UWorldBuilderMissionSubsystem::HandlePatrolFinished(AEnemyWaveSpawner* Spawner)
{
	HandlePatrolSpawned(Spawner, {});
}

TArray<AActor*> UWorldBuilderMissionSubsystem::GetActors(const int32 Key) const
{
	TArray<AActor*> Actors;
	const TArray<TWeakObjectPtr<AActor>>* const Found = M_Actors.Find(Key);
	for (int32 Index = 0; Found && Index < Found->Num(); ++Index)
	{
		if ((*Found)[Index].IsValid())
		{
			Actors.Add((*Found)[Index].Get());
		}
	}
	return Actors;
}

// ------------------------------------------------------------------------------------------------------ Objectives

void UWorldBuilderMissionSubsystem::TryStartObjectives()
{
	using namespace WorldBuilderMissionPrivate;
	const bool bIsLate = GetWorld()->GetTimeSeconds() - M_ForcesRequestedSeconds > LongestWaitSeconds;
	if (M_PendingSpawns.Num() > 0 && not bIsLate)
	{
		return;
	}
	if (M_PendingSpawns.Num() > 0)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("Custom mission: %d forces of the map did not arrive; the objectives start without them."), M_PendingSpawns.Num()));
		// What still comes stays an ordinary enemy, so an objective never grows once the player sees it.
		M_PendingSpawns.Reset();
	}
	GetWorld()->GetTimerManager().ClearTimer(M_StartTimerHandle);
	const TArray<FWorldBuilderObjective>& Objectives = M_Document->Mission.Objectives;
	for (const FWorldBuilderObjective& Objective : Objectives)
	{
		if (Objective.GetNeedsTargets() && not GetHadTargets(Objective))
		{
			StopWithoutTargets(Objective.Title);
			return;
		}
	}
	StartTimedGroups();
	bM_HasStartedObjectives = true;
	M_JudgedSeconds = GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		FWorldBuilderObjectiveProgress& Progress = M_Progress.AddDefaulted_GetRef();
		Progress.TargetsAtStart = CountLivingTargets(Objectives[Index]);
		const bool bIsHeld = WorldBuilderTriggers::GetIsObjectiveHeld(M_Document->Mission, Index);
		Progress.Left = bIsHeld ? FWorldBuilderObjectiveProgress::Waiting : Progress.Left;
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION objective %d of kind %d has %d targets"), Index,
		       static_cast<int32>(Objectives[Index].Kind), M_Progress[Index].TargetsAtStart);
	}
	constexpr bool bLoops = true;
	GetWorld()->GetTimerManager().SetTimer(M_JudgeTimerHandle, this, &UWorldBuilderMissionSubsystem::JudgeObjectives,
	                                       JudgeSeconds, bLoops);
}

bool UWorldBuilderMissionSubsystem::GetHadTargets(const FWorldBuilderObjective& Objective) const
{
	return Objective.Targets.ContainsByPredicate([this](const int32 Key) { return CountArrived(Key) > 0; });
}

int32 UWorldBuilderMissionSubsystem::CountLivingTargets(const FWorldBuilderObjective& Objective) const
{
	int32 Count = 0;
	for (const int32 Key : Objective.Targets)
	{
		Count += Algo::CountIf(GetActors(Key), [](AActor* Actor) { return RTSFunctionLibrary::RTSIsValid(Actor); });
	}
	return Count;
}

int32 UWorldBuilderMissionSubsystem::CountUnitsIn(const FWorldBuilderPoint& Region, const uint8 Player) const
{
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Units))
	{
		return 0;
	}
	const auto GetIsInside = [&Region](AActor* const Unit)
	{
		return RTSFunctionLibrary::RTSIsValid(Unit) && Region.GetContains(FVector2D(Unit->GetActorLocation()));
	};
	return static_cast<int32>(Algo::CountIf(Units->GetSquadUnitsOfPlayer(Player), GetIsInside)
		+ Algo::CountIf(Units->GetPlayerTanks(Player), GetIsInside));
}

int32 UWorldBuilderMissionSubsystem::CountPlayerUnitsIn(const FWorldBuilderPoint& Region) const
{
	return CountUnitsIn(Region, WorldBuilderMissionPrivate::HumanPlayer)
		+ (bM_IsCoop ? CountUnitsIn(Region, FRTSMatchSlots::Guest) : 0);
}

FWorldBuilderObjectiveSight UWorldBuilderMissionSubsystem::LookAt(const FWorldBuilderObjective& Objective) const
{
	FWorldBuilderObjectiveSight Sight;
	Sight.Targets = CountLivingTargets(Objective);
	const FWorldBuilderPoint* const Region = Objective.GetNeedsRegion() ? M_Document->Mission.FindRegion(Objective.PointKey)
	                                                                    : nullptr;
	if (not Region)
	{
		return Sight;
	}
	Sight.PlayerUnits = CountPlayerUnitsIn(*Region);
	Sight.EnemyUnits = CountUnitsIn(*Region, static_cast<uint8>(GetEnemyPlayer()));
	return Sight;
}

TArray<int32> UWorldBuilderMissionSubsystem::GetObjectivesLeft() const
{
	TArray<int32> Left;
	for (const FWorldBuilderObjectiveProgress& Progress : M_Progress)
	{
		Left.Add(Progress.Left);
	}
	return Left;
}

int32 UWorldBuilderMissionSubsystem::GetCompletedObjectives() const
{
	return static_cast<int32>(Algo::CountIf(M_Progress, [](const FWorldBuilderObjectiveProgress& Progress)
	{
		return Progress.Left == FWorldBuilderObjectiveProgress::Done;
	}));
}

bool UWorldBuilderMissionSubsystem::GetHasPlates() const
{
	if (bM_IsCoop)
	{
		return true;
	}
	if (not IsValid(M_KeepHQ) || not M_KeepHQ->GetHasMissionStarted())
	{
		return false;
	}
	for (int32 Index = 0; Index < M_Objectives.Num(); ++Index)
	{
		const bool bIsWaiting = M_Progress[Index].Left == FWorldBuilderObjectiveProgress::Waiting;
		if (not bIsWaiting && not M_Objectives[Index]->GetHasMissionStarted())
		{
			return false;
		}
	}
	return true;
}

// -------------------------------------------------------------------------------------------------------- Triggers

void UWorldBuilderMissionSubsystem::JudgeTriggers()
{
	const TArray<FWorldBuilderTrigger>& Triggers = M_Document->Mission.Triggers;
	for (int32 Index = 0; Index < Triggers.Num(); ++Index)
	{
		const uint32 Bit = 1u << Index;
		if ((M_HappenedTriggers & Bit) != 0 || not GetHappens(Triggers[Index]))
		{
			continue;
		}
		M_HappenedTriggers |= Bit;
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION trigger %d of cause %d happens after %.0f s"), Index,
		       static_cast<int32>(Triggers[Index].Cause), M_PlayedSeconds);
		RunTrigger(Triggers[Index]);
	}
}

bool UWorldBuilderMissionSubsystem::GetHappens(const FWorldBuilderTrigger& Trigger) const
{
	switch (Trigger.Cause)
	{
	case EWorldBuilderTriggerCause::EnterRegion:
	{
		const FWorldBuilderPoint* const Region = M_Document->Mission.FindRegion(Trigger.PointKey);
		return Region && CountPlayerUnitsIn(*Region) > 0;
	}
	case EWorldBuilderTriggerCause::Destroyed:
	{
		const bool bIsAlive = GetActors(Trigger.TargetKey).ContainsByPredicate([](AActor* const Actor)
		{
			return RTSFunctionLibrary::RTSIsValid(Actor);
		});
		// What stayed away at this difficulty was never destroyed.
		return CountArrived(Trigger.TargetKey) > 0 && not bIsAlive;
	}
	case EWorldBuilderTriggerCause::ObjectiveDone:
		return M_Progress.IsValidIndex(Trigger.Objective)
			&& M_Progress[Trigger.Objective].Left == FWorldBuilderObjectiveProgress::Done;
	default:
		return M_PlayedSeconds >= Trigger.Minutes * WorldBuilderMissionPrivate::SecondsPerMinute;
	}
}

void UWorldBuilderMissionSubsystem::RunTrigger(const FWorldBuilderTrigger& Trigger)
{
	const FWorldBuilderMission& Map = M_Document->Mission;
	for (const int32 Key : Trigger.Forces)
	{
		const FWorldBuilderGroup* const Force = Map.FindGroup(Key);
		if (Force && Force->GetHasTiming() && not M_SendTimerHandles.Contains(Key))
		{
			StartTimedGroup(*Force);
		}
	}
	StartObjective(Trigger.StartedObjective);
	TArray<uint8> Players = {WorldBuilderMissionPrivate::HumanPlayer};
	if (bM_IsCoop)
	{
		Players.Add(FRTSMatchSlots::Guest);
	}
	const FWorldBuilderPoint* const Revealed = Map.FindRegion(Trigger.RevealedKey);
	for (const uint8 Player : Players)
	{
		WorldBuilderTriggerEffects::GiveResources(*this, Trigger, Player);
		if (Revealed)
		{
			WorldBuilderTriggerEffects::RevealRegion(*GetWorld(), *M_Terrain, *Revealed, Player);
		}
	}
	if (not bM_IsCoop)
	{
		// In co-op the director of each PC does this, from the status that both have.
		WorldBuilderTriggerEffects::MarkObjective(*GetWorld(), Map, Trigger);
		WorldBuilderTriggerEffects::ShowMessage(*GetWorld(), Trigger);
	}
}

void UWorldBuilderMissionSubsystem::StartObjective(const int32 Index)
{
	if (not M_Progress.IsValidIndex(Index) || M_Progress[Index].Left != FWorldBuilderObjectiveProgress::Waiting)
	{
		return;
	}
	M_Progress[Index].Begin(CountLivingTargets(M_Document->Mission.Objectives[Index]));
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION objective %d starts by a trigger"), Index);
	AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(this);
	if (M_Objectives.IsValidIndex(Index) && IsValid(Manager))
	{
		Manager->ActivateNewMission(M_Objectives[Index]);
	}
}

// ------------------------------------------------------------------------------------------------------------- End

void UWorldBuilderMissionSubsystem::JudgeObjectives()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const float PassedSeconds = static_cast<float>(Now - M_JudgedSeconds);
	M_JudgedSeconds = Now;
	if (not GetHasPlates())
	{
		return;
	}
	M_PlayedSeconds += PassedSeconds;
	const TArray<FWorldBuilderObjective>& Objectives = M_Document->Mission.Objectives;
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		const int32 ShownLeft = M_Progress[Index].Left;
		M_Progress[Index].Advance(Objectives[Index], LookAt(Objectives[Index]), PassedSeconds);
		if (M_Progress[Index].Left != ShownLeft)
		{
			ShowObjective(Index);
		}
	}
	JudgeTriggers();
	const EWorldBuilderOutcome Outcome = WorldBuilderObjectives::GetOutcome(Objectives, GetObjectivesLeft());
	if (Outcome != EWorldBuilderOutcome::Open)
	{
		EndMission(Outcome);
	}
}

void UWorldBuilderMissionSubsystem::ShowObjective(const int32 Index)
{
	const int32 Left = M_Progress[Index].Left;
	const bool bIsDone = Left == FWorldBuilderObjectiveProgress::Done;
	const bool bIsLost = Left == FWorldBuilderObjectiveProgress::Lost;
	if (bIsDone || bIsLost)
	{
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION objective %d is %s"), Index,
		       bIsDone ? TEXT("done") : TEXT("lost"));
	}
	if (not M_Objectives.IsValidIndex(Index))
	{
		return;
	}
	if (bIsDone || bIsLost)
	{
		M_Objectives[Index]->Finish(bIsDone);
		return;
	}
	M_Objectives[Index]->ShowProgress(WorldBuilderObjectiveTexts::GetProgress(M_Document->Mission.Objectives[Index], Left));
}

void UWorldBuilderMissionSubsystem::EndMission(const EWorldBuilderOutcome Outcome)
{
	GetWorld()->GetTimerManager().ClearTimer(M_JudgeTimerHandle);
	if (bM_IsCoop)
	{
		return;
	}
	const bool bIsWon = Outcome == EWorldBuilderOutcome::Won;
	for (int32 Index = 0; bIsWon && Index < M_Progress.Num(); ++Index)
	{
		if (M_Progress[Index].Left == FWorldBuilderObjectiveProgress::Waiting)
		{
			// The player never saw this one.
			continue;
		}
		// Buildings to protect without a time are safe only now.
		M_Progress[Index].Left = FWorldBuilderObjectiveProgress::Done;
		ShowObjective(Index);
	}
	constexpr bool bLoops = false;
	GetWorld()->GetTimerManager().SetTimer(M_EndTimerHandle, this,
	                                       bIsWon ? &UWorldBuilderMissionSubsystem::WinMission
	                                              : &UWorldBuilderMissionSubsystem::LoseMission,
	                                       WorldBuilderMissionPrivate::EndDelaySeconds, bLoops);
}

void UWorldBuilderMissionSubsystem::StopWithoutTargets(const FString& ObjectiveTitle)
{
	// Going on would hand the player this objective for nothing.
	bM_HasFailed = true;
	RTSFunctionLibrary::ReportError(TEXT("Custom mission: no target could be spawned for the objective: ") + ObjectiveTitle);
	if (bM_IsCoop)
	{
		return;
	}
	if (const UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this))
	{
		Session->ReturnToMainMenu();
	}
}

void UWorldBuilderMissionSubsystem::WinMission() const
{
	if (not IsValid(EnemyMissionPlayers::LivingHQ(this, WorldBuilderMissionPrivate::HumanPlayer)))
	{
		// The defeat for the lost headquarters is on its way; it takes longer than a victory.
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION no victory: the headquarters is lost"));
		return;
	}
	AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(Manager))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: no mission manager to show the victory."));
		return;
	}
	constexpr bool bShowBackToMenu = true;
	Manager->TriggerVictoryWithReason(bShowBackToMenu, LOCTEXT("VictoryReason", "All objectives completed"));
}

void UWorldBuilderMissionSubsystem::LoseMission() const
{
	AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(Manager) || not IsValid(EnemyMissionPlayers::LivingHQ(this, WorldBuilderMissionPrivate::HumanPlayer)))
	{
		// Without a headquarters the game's own defeat is on its way.
		return;
	}
	Manager->TriggerDefeat(ERTSDefeatType::LostMainObjective);
}

#undef LOCTEXT_NAMESPACE
