// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMissionSubsystem.h"

#include "Algo/Count.h"
#include "Algo/StableSort.h"
#include "Algo/Transform.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseHQMission/DontLoseHQMission.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/TrainingRestriction/MissionTrainingRestrictionSubsystem.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Skirmish/SkirmishOutcomeSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadReplacement.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderUnitLimit.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "TimerManager.h"
#include "WorldBuilderEnemyController.h"
#include "WorldBuilderEnemySpawners.h"
#include "WorldBuilderIntro.h"
#include "WorldBuilderObjectiveMission.h"
#include "WorldBuilderOwnedUnits.h"
#include "WorldBuilderTriggerWorld.h"
#include "WorldBuilderUnitRules.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMission"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderMission, Log, All);

namespace WorldBuilderMissionPrivate
{
	constexpr uint8 HumanPlayer = 1;
	// FWorldBuilderShot::Flight of the intro.
	constexpr int32 IntroFlight = 0;
	// More than a match can use, so a wave never comes short: WorldBuilderUnitLimit holds back whole waves.
	constexpr int32 PlentyOfSupply = 1000000;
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
	// Of half the width of the map: so far from its middle the aircraft of an enemy without a base come from.
	constexpr double NearestControllerPart = 0.5;
	// The soldiers of a squad load after the squad itself, and only then can it move.
	constexpr float SquadLoadStepSeconds = 0.5f;
	constexpr float SquadLoadMaxSeconds = 15.f;

	/**
	 * @param Flight FWorldBuilderShot::Flight.
	 * @return The shots of the intro or of a flight, for the camera of the game.
	 */
	TArray<FMissionCameraTourShot> MakeTour(const FWorldBuilderMission& Map, const UWorldBuilderTerrain& Terrain, const int32 Flight)
	{
		return WorldBuilderIntro::MakeTour(WorldBuilderShots::ListFlight(Map.Shots, Flight), [&Terrain](const FVector2D& Place)
		{
			return Terrain.GetGroundZ(FVector(Place, 0.0));
		});
	}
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
	if (UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this))
	{
		M_TestLog = Session->GetTestMatch().Begin(Document->Header.Id);
	}
	RemoveAbsentGroups();
	RemoveWrongTargets();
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
	// The world has begun play long before both people are there, so OnWorldBeginPlay did not do this.
	WatchReplacedSquads();
	RemoveAbsentGroups();
	RemoveWrongTargets();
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
		return not Group.GetComesAt(Difficulty) || not GetCanCome(Group);
	});
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION difficulty %d keeps %d groups away"),
	       static_cast<int32>(Difficulty), Removed);
}

bool UWorldBuilderMissionSubsystem::GetCanCome(const FWorldBuilderGroup& Group)
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const bool bHasUnits = not IsValid(Catalog) || Group.Units.ContainsByPredicate([Catalog](const FWorldBuilderUnits& Kind)
	{
		return Kind.Count > 0 && Catalog->FindUnit(Kind.UnitId);
	});
	if (bHasUnits && Group.GetHasGoal())
	{
		return true;
	}
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION group %d stays away: it has no %s"), Group.Key,
	       bHasUnits ? TEXT("way to go") : TEXT("units"));
	return false;
}

void UWorldBuilderMissionSubsystem::RemoveWrongTargets() const
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not IsValid(Catalog))
	{
		return;
	}
	for (FWorldBuilderObjective& Objective : M_Document->Mission.Objectives)
	{
		const EWorldBuilderObjectiveKind Kind = Objective.Kind;
		const int32 Removed = Objective.Targets.RemoveAll([this, Catalog, Kind](const int32 Key)
		{
			const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(Key);
			return Group ? Group->GetIsOwn() != (Kind == EWorldBuilderObjectiveKind::Protect)
			             : not WorldBuilderOwnedObjects::GetFitsObjective(*M_Document, *Catalog, Key, Kind);
		});
		if (Removed > 0)
		{
			UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION an objective goes without %d targets"), Removed);
		}
	}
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

void UWorldBuilderMissionSubsystem::ChangePlayerRules(const EWorldBuilderUnitKind Kind, const bool bIsBlocked)
{
	// The document of a running match is a copy, so the map itself keeps its rules.
	FWorldBuilderPlayerRules& Rules = M_Document->Mission.PlayerRules;
	if (Rules.GetIsBlocked(Kind) == bIsBlocked)
	{
		return;
	}
	Rules.SetIsBlocked(Kind, bIsBlocked);
	UMissionTrainingRestrictionSubsystem* const Restrictions = GetWorld()->GetSubsystem<UMissionTrainingRestrictionSubsystem>();
	if (Rules.BlockedKinds == 0 && IsValid(Restrictions))
	{
		Restrictions->ClearRestriction();
	}
	ApplyPlayerRules();
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION unit kind %d is %s"), static_cast<int32>(Kind),
	       bIsBlocked ? TEXT("blocked") : TEXT("allowed"));
}

void UWorldBuilderMissionSubsystem::HoldStrike(UGlobalAbility& Strike)
{
	M_Strikes.Add(&Strike);
	Strike.OnGlobalAbilityEnded.AddUObject(this, &UWorldBuilderMissionSubsystem::ReleaseStrike);
}

void UWorldBuilderMissionSubsystem::ReleaseStrike(UGlobalAbility* const Strike)
{
	M_Strikes.Remove(Strike);
}

void UWorldBuilderMissionSubsystem::Deinitialize()
{
	M_Screen.Stop(*GetWorld());
	M_TriggerRunner.Reset();
	M_TriggerWorld.Reset();
	M_Strikes.Reset();
	Super::Deinitialize();
}

int32 UWorldBuilderMissionSubsystem::GetEnemyPlayer() const
{
	return bM_IsCoop ? static_cast<int32>(FRTSMatchSlots::Soviet) : RTSPlayers::FirstAIPlayer;
}

int32 UWorldBuilderMissionSubsystem::GetOwnerOf(const FWorldBuilderGroup& Group) const
{
	if (not Group.GetIsOwn())
	{
		return GetEnemyPlayer();
	}
	return bM_IsCoop && Group.bForSecondPlayer ? static_cast<int32>(FRTSMatchSlots::Guest)
	                                          : static_cast<int32>(WorldBuilderMissionPrivate::HumanPlayer);
}

void UWorldBuilderMissionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (GetIsMissionRunning())
	{
		WatchReplacedSquads();
		StartForcesTimer();
	}
}

void UWorldBuilderMissionSubsystem::WatchReplacedSquads()
{
	SquadReplacement::OnReplaced().AddUObject(this, &UWorldBuilderMissionSubsystem::HandleSquadReplaced);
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
	FVector2D Position = Starts.IsEmpty() ? FVector2D::ZeroVector : -Starts[0].Position;
	const double NearestCm = M_Document->Header.GetHalfExtentCm() * WorldBuilderMissionPrivate::NearestControllerPart;
	if (Position.Size() < NearestCm)
	{
		// A player in the middle of the map would have the aircraft come from their own base.
		Position = (Position.IsNearlyZero() ? FVector2D::UnitX() : Position.GetSafeNormal()) * NearestCm;
	}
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
		const FString Description = WorldBuilderObjectiveTriggers::GetDescription(Map, Index);
		Mission->InitObjective(WorldBuilderObjectiveTexts::GetTitle(Map, Index),
		                       Description.TrimStartAndEnd().IsEmpty() ? WorldBuilderObjectiveTexts::GetRule(Objective, Map)
		                                                               : FText::FromString(Description), Objective.bIsBonus);
		M_Objectives.Add(Mission);
		if (not WorldBuilderTriggers::GetIsObjectiveHeld(Map, Index))
		{
			Manager->Missions.Add(Mission);
		}
	}
	UWorldBuilderKeepHQMission* const KeepHQ = NewObject<UWorldBuilderKeepHQMission>(*Manager);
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
	// With the unit limit there may be no room for the last ones, so what an objective needs comes first.
	TArray<const FWorldBuilderGroup*> Groups;
	Algo::Transform(M_Document->Mission.Groups, Groups, [](const FWorldBuilderGroup& Group) { return &Group; });
	Algo::StableSortBy(Groups, [this](const FWorldBuilderGroup* const Group)
	{
		return M_Document->Mission.Objectives.ContainsByPredicate([Group](const FWorldBuilderObjective& Objective)
		{
			return Objective.Targets.Contains(Group->Key);
		}) ? 0 : 1;
	});
	for (const FWorldBuilderGroup* const Group : Groups)
	{
		SpawnFirstUnitsOf(*Group, *Catalog, *Spawner);
	}
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION forces requested groups=%d waiting for %d"),
	       M_Document->Mission.Groups.Num(), M_PendingSpawns.Num());
}

void UWorldBuilderMissionSubsystem::SpawnFirstUnitsOf(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog,
                                                      ARTSAsyncSpawner& Spawner)
{
	switch (Group.Type)
	{
	case EWorldBuilderGroupType::Guard:
		SpawnUnits(Group, Catalog, Spawner);
		break;
	case EWorldBuilderGroupType::Patrol:
		if (GetRoomFor(GetEnemyPlayer()) > 0)
		{
			SpawnWaves(Group, Catalog);
			break;
		}
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION patrol %d is left out: too many units"), Group.Key);
		break;
	case EWorldBuilderGroupType::Own:
		if (WorldBuilderTriggers::GetStandsAtStart(M_Document->Mission, Group))
		{
			M_SentCounts.Add(Group.Key, 1);
			M_ArrivalCounts.Add(Group.Key, 1);
			SpawnUnits(Group, Catalog, Spawner);
		}
		break;
	default:
		// StartTimedGroups sends the others.
		break;
	}
}

int32 UWorldBuilderMissionSubsystem::GetRoomFor(const int32 Player) const
{
	const FWorldBuilderMatchRules& Rules = M_Document->Mission.MatchRules;
	if (not Rules.bHasUnitLimit)
	{
		return MAX_int32;
	}
	int32 Coming = 0;
	for (const TPair<int32, FPendingSpawn>& Spawn : M_PendingSpawns)
	{
		Coming += Spawn.Value.Player == Player ? Spawn.Value.Units : 0;
	}
	for (const TPair<TWeakObjectPtr<AActor>, int32>& Arrival : M_ComingUnits)
	{
		const bool bCounts = Player == GetEnemyPlayer() && Arrival.Key.IsValid();
		Coming += bCounts ? Arrival.Value : 0;
	}
	return WorldBuilderUnitLimit::GetRoom(Rules, CountUnitsOf(Player), Coming);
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
	Controller->SetEnemyWaveSupply(WorldBuilderMissionPrivate::PlentyOfSupply);
}

FVector UWorldBuilderMissionSubsystem::GetStandingPlace(const FVector2D& Position) const
{
	const FVector Ground(Position, M_Terrain->GetGroundZ(FVector(Position, 0.0)));
	return EnemyPlacement::ProjectToNavigationIfPossible(GetWorld(), Ground)
		+ FVector(0.0, 0.0, WorldBuilderMissionPrivate::UnitLiftCm);
}

void UWorldBuilderMissionSubsystem::SpawnUnits(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog,
                                               ARTSAsyncSpawner& Spawner)
{
	int32 PlaceIndex = 0;
	const int32 Owner = GetOwnerOf(Group);
	const int32 Room = GetRoomFor(Owner);
	for (const FWorldBuilderUnits& Kind : Group.Units)
	{
		const FWorldBuilderUnitEntry* const Unit = Catalog.FindUnit(Kind.UnitId);
		for (int32 Index = 0; Unit && Index < Kind.Count && PlaceIndex < Room; ++Index)
		{
			const FVector2D Offset(EnemyPlacement::GetRingSpreadOffset(PlaceIndex++));
			const int32 SpawnId = AddPendingSpawn(Group.Key, Owner);
			const auto OnSpawned = [this, Key = Group.Key, Offset](const FTrainingOption&, AActor* SpawnedActor, const int32 Id)
			{
				HandleUnitSpawned(Id, Key, Offset, SpawnedActor);
			};
			const bool bIsRequested = Spawner.AsyncSpawnOptionAtLocation(
				Unit->Unit.ToTrainingOption(), GetStandingPlace(Group.Position + Offset), this, SpawnId, OnSpawned,
				FRotator(0.0, Group.Yaw, 0.0), Owner);
			if (not bIsRequested)
			{
				FinishPendingSpawn(SpawnId, {});
			}
		}
	}
	if (PlaceIndex >= Room)
	{
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION player %d is full after %d units of group %d"), Owner,
		       PlaceIndex, Group.Key);
	}
}

void UWorldBuilderMissionSubsystem::HandleUnitSpawned(const int32 SpawnId, const int32 Key, const FVector2D& Offset,
                                                      AActor* const Unit)
{
	FinishPendingSpawn(SpawnId, {Unit});
	const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(Key);
	if (IsValid(Unit) && Group && Group->GetIsOwn() && not Group->Route.IsEmpty())
	{
		constexpr float NotWaited = 0.f;
		OrderAlongRoute(Unit, Key, Offset, NotWaited);
	}
}

void UWorldBuilderMissionSubsystem::OrderAlongRoute(const TWeakObjectPtr<AActor> WeakUnit, const int32 Key,
                                                    const FVector2D Offset, const float SecondsWaited)
{
	using namespace WorldBuilderMissionPrivate;
	const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(Key);
	ICommands* const Commands = Cast<ICommands>(WeakUnit.Get());
	if (not Group || not Commands)
	{
		return;
	}
	const ASquadController* const Squad = Cast<ASquadController>(WeakUnit.Get());
	const bool bIsLoading = IsValid(Squad) && not Squad->GetIsSquadFullyLoaded() && SecondsWaited < SquadLoadMaxSeconds;
	// Nothing takes an order in the moment that it appears.
	if (SecondsWaited <= 0.f || bIsLoading)
	{
		constexpr bool bLoops = false;
		FTimerHandle Handle;
		GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(
			                                       this, &UWorldBuilderMissionSubsystem::OrderAlongRoute, WeakUnit, Key, Offset,
			                                       SecondsWaited + SquadLoadStepSeconds), SquadLoadStepSeconds, bLoops);
		return;
	}
	FVector2D Last = Group->Position;
	for (int32 Index = 0; Index < Group->Route.Num(); ++Index)
	{
		const FVector2D& Stop = Group->Route[Index].Position;
		const FVector2D Way = Stop - Last;
		const FRotator Facing(0.0, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0.0);
		const bool bIsFirst = Index == 0;
		(void)Commands->MoveToLocation(GetStandingPlace(Stop + Offset), bIsFirst, Facing);
		Last = Stop;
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
		M_PatrolSpawnIds.Add(Spawner, AddPendingSpawn(Group.Key, GetEnemyPlayer(), Group.GetUnitCount()));
		Spawner->OnWaveUnitsSpawned.AddDynamic(this, &UWorldBuilderMissionSubsystem::HandlePatrolSpawned);
		Spawner->OnSpawnerFinished.AddDynamic(this, &UWorldBuilderMissionSubsystem::HandlePatrolFinished);
	}
	else
	{
		M_WaveKeys.Add(Spawner, Group.Key);
		M_ComingUnits.Add(Spawner, Group.GetUnitCount());
		Spawner->OnWaveUnitsSpawned.AddDynamic(this, &UWorldBuilderMissionSubsystem::HandleWaveSpawned);
		Spawner->OnSpawnerFinished.AddDynamic(this, &UWorldBuilderMissionSubsystem::HandlePatrolFinished);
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
	AirDrop->InitFromGroup(Group, Catalog, M_Document->Mission.EnemyAI.Faction);
	AirDrop->SetDestroyWhenFinished(true);
	M_ComingUnits.Add(AirDrop, Group.GetUnitCount());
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
	// The first of a player's force can stand on the map already.
	const int32 Sent = M_SentCounts.FindRef(Group.Key);
	if (Group.Repeats > 0 && Sent >= Group.Repeats)
	{
		return;
	}
	const float FirstDelay = Sent > 0 ? Interval : FMath::Max(Group.FirstMinutes * SecondsPerMinute, ShortestDelaySeconds);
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
	if (GetRoomFor(GetOwnerOf(*Group)) <= 0)
	{
		// It does not count as sent, so it comes with the next turn of its clock when there is room again.
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION arrival of group %d waits: too many units"), Key);
		return;
	}
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (Group->GetIsOwn() && not IsValid(Spawner))
	{
		return;
	}
	int32& Sent = M_SentCounts.FindOrAdd(Key);
	++Sent;
	++M_ArrivalCounts.FindOrAdd(Key);
	M_ArrivalStarts.Add(Key, CountArrived(Key));
	if (Group->Repeats > 0 && Sent >= Group->Repeats)
	{
		GetWorld()->GetTimerManager().ClearTimer(M_SendTimerHandles.FindOrAdd(Key));
	}
	if (bIsAirDrop)
	{
		SpawnAirDrop(*Group, *Catalog);
		return;
	}
	if (Group->GetIsOwn())
	{
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION force %d of player %d arrives"), Key, GetOwnerOf(*Group));
		SpawnUnits(*Group, *Catalog, *Spawner);
		return;
	}
	SpawnWaves(*Group, *Catalog);
}

int32 UWorldBuilderMissionSubsystem::CountUnitsOf(const int32 Player) const
{
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Units))
	{
		return 0;
	}
	const uint8 Owner = static_cast<uint8>(Player);
	TSet<const ASquadController*> Squads;
	for (const ASquadUnit* const Soldier : Units->GetSquadUnitsOfPlayer(Owner))
	{
		Squads.Add(Soldier->GetSquadControllerChecked());
	}
	int32 Vehicles = 0;
	for (const ATankMaster* const Vehicle : Units->GetPlayerTanks(Owner))
	{
		// A truck that became a building is no unit any more.
		const ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(Vehicle);
		Vehicles += not Truck || Truck->GetIsInTruckMode() ? 1 : 0;
	}
	return Squads.Num() + Vehicles;
}

int32 UWorldBuilderMissionSubsystem::AddPendingSpawn(const int32 Key, const int32 Player, const int32 Units)
{
	M_PendingSpawns.Add(++M_LastSpawnId, {Key, Player, Units});
	return M_LastSpawnId;
}

void UWorldBuilderMissionSubsystem::FinishPendingSpawn(const int32 SpawnId, const TArray<AActor*>& Actors)
{
	FPendingSpawn Spawn;
	if (not M_PendingSpawns.RemoveAndCopyValue(SpawnId, Spawn))
	{
		return;
	}
	for (AActor* const Actor : Actors)
	{
		if (IsValid(Actor))
		{
			M_Actors.FindOrAdd(Spawn.Key).Add(Actor);
			continue;
		}
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a unit of the map could not be spawned."));
	}
}

void UWorldBuilderMissionSubsystem::NoteUnitLanded(const int32 SpawnId, AActor* const Unit)
{
	FPendingSpawn* const Spawn = M_PendingSpawns.Find(SpawnId);
	if (not Spawn || not IsValid(Unit))
	{
		return;
	}
	M_Actors.FindOrAdd(Spawn->Key).Add(Unit);
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION %s of player %d is down at %s"), *GetNameSafe(Unit), Spawn->Player,
	       *FWorldBuilderTriggerWorld::GetPlaceOf(*Unit).ToString());
	// It counts as a unit of its player from now on.
	Spawn->Units = FMath::Max(Spawn->Units - 1, 0);
	if (Spawn->Units == 0)
	{
		M_PendingSpawns.Remove(SpawnId);
	}
}

bool UWorldBuilderMissionSubsystem::GetIsPending(const int32 Key) const
{
	for (const TPair<int32, FPendingSpawn>& Spawn : M_PendingSpawns)
	{
		if (Spawn.Value.Key == Key)
		{
			return true;
		}
	}
	return false;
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
	M_ComingUnits.Remove(Spawner);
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
	if (int32* const Coming = M_ComingUnits.Find(AirDrop))
	{
		*Coming = FMath::Max(*Coming - 1, 0);
	}
	const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(Key);
	if (Group && FWorldBuilderAirPatrols::GetIsWanted(*Group))
	{
		M_AirPatrols.NoteLanded(AirDrop, Unit, Key, M_ComingUnits.FindRef(AirDrop));
	}
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION air drop of group %d landed %s"), Key, *GetNameSafe(Unit));
}

int32 UWorldBuilderMissionSubsystem::CountArrived(const int32 Key) const
{
	const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Actors.Find(Key);
	const UWorldBuilderOwnedUnits* const OwnedUnits = GetOwnedUnits();
	if (not Arrived && IsValid(OwnedUnits))
	{
		return OwnedUnits->CountArrived(Key);
	}
	return Arrived ? Arrived->Num() : 0;
}

const UWorldBuilderOwnedUnits* UWorldBuilderMissionSubsystem::GetOwnedUnits() const
{
	return GetWorld()->GetSubsystem<UWorldBuilderOwnedUnits>();
}

void UWorldBuilderMissionSubsystem::HandlePatrolFinished(AEnemyWaveSpawner* Spawner)
{
	M_ComingUnits.Remove(Spawner);
	HandlePatrolSpawned(Spawner, {});
}

TArray<AActor*> UWorldBuilderMissionSubsystem::GetActors(const int32 Key) const
{
	TArray<AActor*> Actors;
	const TArray<TWeakObjectPtr<AActor>>* const Found = M_Actors.Find(Key);
	const UWorldBuilderOwnedUnits* const OwnedUnits = GetOwnedUnits();
	if (not Found && IsValid(OwnedUnits))
	{
		return OwnedUnits->GetActors(Key);
	}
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
	const UWorldBuilderOwnedUnits* const OwnedUnits = GetOwnedUnits();
	const bool bIsWaiting = M_PendingSpawns.Num() > 0 || (IsValid(OwnedUnits) && not OwnedUnits->GetHasFinished());
	if (bIsWaiting && not bIsLate)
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
	if (not TryFinishIntro())
	{
		return;
	}
	const TArray<FWorldBuilderObjective>& Objectives = M_Document->Mission.Objectives;
	M_IntroEndSeconds = bM_HasBegunIntro ? GetWorld()->GetTimeSeconds() : 0.f;
	GetWorld()->GetTimerManager().ClearTimer(M_StartTimerHandle);
	StartTimedGroups();
	bM_HasStartedObjectives = true;
	M_JudgedSeconds = GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		FWorldBuilderObjectiveProgress& Progress = M_Progress.AddDefaulted_GetRef();
		const bool bIsHeld = WorldBuilderTriggers::GetIsObjectiveHeld(M_Document->Mission, Index);
		Progress.Left = bIsHeld ? FWorldBuilderObjectiveProgress::Waiting : Progress.Left;
		UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION objective %d of kind %d has %d targets"), Index,
		       static_cast<int32>(Objectives[Index].Kind), CountLivingTargets(Objectives[Index]));
	}
	StartTriggers();
	constexpr bool bLoops = true;
	// Headquarters that fall before the first judging count as lost too.
	FreeViewWithoutHQ();
	GetWorld()->GetTimerManager().SetTimer(M_JudgeTimerHandle, this, &UWorldBuilderMissionSubsystem::JudgeObjectives,
	                                       JudgeSeconds, bLoops);
}

bool UWorldBuilderMissionSubsystem::GetHasIntro() const
{
	const bool bCanPlay = not bM_IsCoop || IsValid(M_FilmPlayer);
	return bCanPlay && M_Document.IsValid()
		&& not WorldBuilderShots::ListFlight(M_Document->Mission.Shots, WorldBuilderMissionPrivate::IntroFlight).IsEmpty();
}

bool UWorldBuilderMissionSubsystem::TryFinishIntro()
{
	if (not GetHasIntro())
	{
		return true;
	}
	if (bM_IsCoop)
	{
		return TryFinishCoopIntro();
	}
	if (not IsValid(M_KeepHQ))
	{
		return true;
	}
	if (bM_HasBegunIntro)
	{
		return not M_KeepHQ->GetIsCameraTourPlaying();
	}
	if (not M_KeepHQ->GetHasMissionStarted())
	{
		return false;
	}
	bM_HasBegunIntro = true;
	const TArray<FMissionCameraTourShot> Tour =
		WorldBuilderMissionPrivate::MakeTour(M_Document->Mission, *M_Terrain, WorldBuilderMissionPrivate::IntroFlight);
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION intro with %d shots"), Tour.Num());
	M_KeepHQ->PlayIntro(Tour);
	return false;
}

bool UWorldBuilderMissionSubsystem::TryFinishCoopIntro()
{
	// The camera of the intro runs on the clock that the speed of the match does not change.
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (M_CoopIntro.GetHasBegun())
	{
		return M_CoopIntro.GetIsOver(Now);
	}
	bM_HasBegunIntro = true;
	const TArray<FMissionCameraTourShot> Tour =
		WorldBuilderMissionPrivate::MakeTour(M_Document->Mission, *M_Terrain, WorldBuilderMissionPrivate::IntroFlight);
	M_CoopIntro.Begin(Now, WorldBuilderIntro::GetTourSeconds(Tour));
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION intro with %d shots for both players"), Tour.Num());
	return false;
}

void UWorldBuilderMissionSubsystem::AddFilmPlayer()
{
	if (not IsValid(M_FilmPlayer))
	{
		M_FilmPlayer = UWorldBuilderFilmPlayer::Make(*this);
	}
}

UWorldBuilderKeepHQMission* UWorldBuilderMissionSubsystem::GetFilmMission() const
{
	return IsValid(M_FilmPlayer) ? M_FilmPlayer.Get() : M_KeepHQ.Get();
}

bool UWorldBuilderMissionSubsystem::AskFilm(FWorldBuilderFilm Film)
{
	const TArray<FMissionCameraTourShot> Shots = Film.Shots;
	if (IsValid(M_FilmPlayer))
	{
		// The host lifts the fog for both, so that the guest sees the ground also when the host's own film is left out.
		for (FMissionCameraTourShot& Shot : Film.Shots)
		{
			Shot.RevealRadius = 0.f;
		}
	}
	if (bM_IsCoop && IsValid(M_FilmPlayer))
	{
		// Films wait for each other. The other PC may still show one that was skipped here, so this counts full lengths.
		const double Now = GetWorld()->GetRealTimeSeconds();
		const double Begin = FMath::Max(Now, M_FilmsEndSeconds);
		M_FilmPlayer->RevealFor(Shots, static_cast<float>(Begin - Now));
		M_FilmsEndSeconds = Begin + WorldBuilderIntro::GetFilmSeconds(Film);
	}
	return IsValid(GetFilmMission()) && M_Films.Ask(*GetWorld(), MoveTemp(Film));
}

void UWorldBuilderMissionSubsystem::PlayCoopIntro(const FWorldBuilderMission& Map, const UWorldBuilderTerrain& Terrain)
{
	FWorldBuilderFilm Intro;
	Intro.Shots = WorldBuilderMissionPrivate::MakeTour(Map, Terrain, WorldBuilderMissionPrivate::IntroFlight);
	const bool bWillPlay = not Intro.Shots.IsEmpty() && AskFilm(MoveTemp(Intro));
	UE_CLOG(not bWillPlay, LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION the intro is left out"));
}

void UWorldBuilderMissionSubsystem::AdvanceFilms()
{
	M_Films.Advance(*GetWorld(), GetFilmMission());
	M_Screen.SetHasFilm(M_Films.GetIsPlaying());
}

void UWorldBuilderMissionSubsystem::PlayFilm(const FWorldBuilderMission& Map, const UWorldBuilderTerrain& Terrain,
                                             const FWorldBuilderStatement& Action)
{
	const bool bIsFlight = Action.Kind == EWorldBuilderStatementKind::FlyCamera;
	FWorldBuilderFilm Film;
	// A line without a film has the number of the intro.
	const int32 Number = Action.GetKey(EWorldBuilderField::Film);
	Film.Shots = bIsFlight && Number != INDEX_NONE ? WorldBuilderMissionPrivate::MakeTour(Map, Terrain, Number)
	                                               : TArray<FMissionCameraTourShot>();
	Film.Title = FText::FromString(Action.Text);
	Film.Date = FText::FromString(Action.DateText);
	const bool bIsEmpty = bIsFlight && Film.Shots.IsEmpty();
	const bool bWillPlay = not bIsEmpty && AskFilm(MoveTemp(Film));
	UE_CLOG(not bWillPlay, LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION a flight or title is left out"));
}

float UWorldBuilderMissionSubsystem::GetPlayedSeconds() const
{
	if (GetHasIntro() && not bM_HasStartedObjectives)
	{
		return -1.f;
	}
	return GetWorld()->GetTimeSeconds() - M_IntroEndSeconds;
}

int32 UWorldBuilderMissionSubsystem::GetIntroShot() const
{
	return IsValid(M_KeepHQ) && not bM_HasStartedObjectives ? M_KeepHQ->GetCameraTourShotIndex() : INDEX_NONE;
}

int32 UWorldBuilderMissionSubsystem::CountLivingTargets(const FWorldBuilderObjective& Objective) const
{
	const bool bCountsForces = Objective.Kind == EWorldBuilderObjectiveKind::Protect;
	int32 Count = 0;
	for (const int32 Key : Objective.Targets)
	{
		const int32 Living = CountLiving(Key);
		Count += bCountsForces ? FMath::Min(Living, 1) : Living;
	}
	return Count;
}

int32 UWorldBuilderMissionSubsystem::CountLiving(const int32 Key) const
{
	return static_cast<int32>(Algo::CountIf(GetActors(Key), [](AActor* const Actor)
	{
		return RTSFunctionLibrary::RTSIsValid(Actor);
	}));
}

bool UWorldBuilderMissionSubsystem::GetIsLost(const int32 Key) const
{
	return CountArrived(Key) > 0 && CountLiving(Key) == 0;
}

void UWorldBuilderMissionSubsystem::HandleSquadReplaced(const ASquadController& OldSquad, ASquadController& NewSquad)
{
	if (OldSquad.GetWorld() != GetWorld())
	{
		return;
	}
	for (TPair<int32, TArray<TWeakObjectPtr<AActor>>>& Force : M_Actors)
	{
		TWeakObjectPtr<AActor>* const Unit = Force.Value.FindByPredicate([&OldSquad](const TWeakObjectPtr<AActor>& Each)
		{
			return Each.Get() == &OldSquad;
		});
		if (Unit)
		{
			// The same squad can also stand in the list of what set a trigger off.
			*Unit = &NewSquad;
		}
	}
	if (M_TriggerWorld.IsValid())
	{
		M_TriggerWorld->HandleReplaced(OldSquad, NewSquad);
	}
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
		return WorldBuilderUnitRules::GetIsOnMap(Unit) && Region.GetContains(FVector2D(Unit->GetActorLocation()));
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
	Sight.LostTargets = static_cast<int32>(Algo::CountIf(Objective.Targets, [this](const int32 Key) { return GetIsLost(Key); }));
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
		// One that a trigger completes before it started never gets a plate.
		const bool bIsOpen = M_Progress[Index].Left > FWorldBuilderObjectiveProgress::Done;
		if (bIsOpen && not M_Objectives[Index]->GetHasMissionStarted())
		{
			return false;
		}
	}
	return true;
}

// -------------------------------------------------------------------------------------------------------- Triggers

void UWorldBuilderMissionSubsystem::StartTriggers()
{
	const TArray<FWorldBuilderTrigger>& Triggers = M_Document->Mission.Triggers;
	if (Triggers.IsEmpty())
	{
		return;
	}
	M_TriggerWorld = MakeShared<FWorldBuilderTriggerWorld>(*this);
	M_TriggerRunner = MakeShared<FWorldBuilderTriggerRunner>(Triggers, *M_TriggerWorld, FMath::Rand(), M_Document->Mission.Variables);
	if (M_TestLog.IsValid())
	{
		M_TriggerRunner->Watch(M_TestLog.ToSharedRef());
	}
}

int32 UWorldBuilderMissionSubsystem::GetVariable(const int32 Id) const
{
	return M_TriggerRunner.IsValid() ? M_TriggerRunner->GetVariable(Id) : 0;
}

int32 UWorldBuilderMissionSubsystem::CountHappenedTriggers() const
{
	return M_TriggerRunner.IsValid() ? M_TriggerRunner->CountHappened() : 0;
}

TOptional<FVector2D> UWorldBuilderMissionSubsystem::MapTest_FindLastPlace(const int32 Trigger) const
{
	return M_TriggerWorld.IsValid() ? M_TriggerWorld->FindLastPlace(Trigger) : TOptional<FVector2D>();
}

int32 UWorldBuilderMissionSubsystem::MapTest_CountSkipped(const int32 Trigger) const
{
	return M_TriggerRunner.IsValid() ? M_TriggerRunner->GetSkipped(Trigger) : 0;
}

int32 UWorldBuilderMissionSubsystem::CountTriggerRuns(const int32 Trigger) const
{
	return M_TriggerRunner.IsValid() ? M_TriggerRunner->GetRuns(Trigger) : 0;
}

EWorldBuilderOutcome UWorldBuilderMissionSubsystem::GetForcedOutcome() const
{
	return M_TriggerWorld.IsValid() ? M_TriggerWorld->GetOutcome() : EWorldBuilderOutcome::Open;
}

TArray<FWorldBuilderShownAction> UWorldBuilderMissionSubsystem::GetShownActions() const
{
	return M_TriggerWorld.IsValid() ? M_TriggerWorld->GetShownActions() : TArray<FWorldBuilderShownAction>();
}

TArray<FWorldBuilderShownTimer> UWorldBuilderMissionSubsystem::ListShownTimers() const
{
	return M_TriggerRunner.IsValid() ? M_TriggerRunner->ListShownTimers() : TArray<FWorldBuilderShownTimer>();
}

void UWorldBuilderMissionSubsystem::StartObjective(const int32 Index)
{
	if (not M_Progress.IsValidIndex(Index) || M_Progress[Index].Left != FWorldBuilderObjectiveProgress::Waiting)
	{
		return;
	}
	const FWorldBuilderObjective& Objective = M_Document->Mission.Objectives[Index];
	M_Progress[Index].Begin(Objective, LookAt(Objective));
	UE_LOG(LogWorldBuilderMission, Display, TEXT("RTS_CUSTOM_MISSION objective %d starts by a trigger"), Index);
	AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(this);
	if (M_Objectives.IsValidIndex(Index) && IsValid(Manager))
	{
		Manager->ActivateNewMission(M_Objectives[Index]);
		ShowObjective(Index);
	}
}

void UWorldBuilderMissionSubsystem::ShowObjectiveText(const FWorldBuilderStatement& Action)
{
	// In co-op there are no plates.
	if (not M_Objectives.IsValidIndex(Action.Objective) || not IsValid(M_Objectives[Action.Objective]))
	{
		return;
	}
	const int32 Left = M_Progress.IsValidIndex(Action.Objective) ? M_Progress[Action.Objective].Left
		                                                            : FWorldBuilderObjectiveProgress::Done;
	if (Left == FWorldBuilderObjectiveProgress::Done || Left == FWorldBuilderObjectiveProgress::Lost)
	{
		// Its plate may show another objective by now.
		return;
	}
	const FText Text = FText::FromString(Action.Text);
	if (Action.Kind == EWorldBuilderStatementKind::SetObjectiveTitle)
	{
		M_Objectives[Action.Objective]->SetTitle(Text);
		return;
	}
	M_Objectives[Action.Objective]->SetRule(Text);
}

// ------------------------------------------------------------------------------------------------------------- End

bool UWorldBuilderMissionSubsystem::GetIsEnemyBaseGone()
{
	const USkirmishOutcomeSubsystem* const Outcome = GetWorld()->GetSubsystem<USkirmishOutcomeSubsystem>();
	if (not IsValid(Outcome))
	{
		return false;
	}
	const bool bHasBase = Outcome->GetProductionAssets(GetEnemyPlayer()).Num() > 0;
	bM_HadEnemyBase |= bHasBase;
	return bM_HadEnemyBase && not bHasBase;
}

EWorldBuilderOutcome UWorldBuilderMissionSubsystem::GetOutcomeWithoutTriggers(const float PassedSeconds)
{
	const FWorldBuilderMission& Mission = M_Document->Mission;
	const EWorldBuilderOutcome Outcome = WorldBuilderObjectives::GetOutcome(Mission.Objectives, GetObjectivesLeft());
	// The co-op director looks at the base itself.
	const bool bIsAboutBase = not bM_IsCoop && M_Document->GetHasEnemyBase() && not Mission.GetCanBeWon() && not Mission.GetIsWonByTrigger();
	if (Outcome != EWorldBuilderOutcome::Open || not bIsAboutBase)
	{
		return Outcome;
	}
	constexpr float SecondsToWin = 2.f;
	M_NoBaseSeconds = GetIsEnemyBaseGone() ? M_NoBaseSeconds + PassedSeconds : 0.f;
	return M_NoBaseSeconds >= SecondsToWin ? EWorldBuilderOutcome::Won : EWorldBuilderOutcome::Open;
}

void UWorldBuilderMissionSubsystem::LookByTriggers(const float PassedSeconds)
{
	if (not M_TriggerRunner.IsValid())
	{
		return;
	}
	M_TriggerWorld->BeginLook();
	M_TriggerRunner->Advance(PassedSeconds);
	M_TriggerWorld->Advance();
}

void UWorldBuilderMissionSubsystem::JudgeObjectives()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const float PassedSeconds = static_cast<float>(Now - M_JudgedSeconds);
	M_JudgedSeconds = Now;
	if (not GetHasPlates())
	{
		return;
	}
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
	LookByTriggers(PassedSeconds);
	if (not bM_IsCoop)
	{
		// The co-op director shows them on both PCs.
		M_Screen.ShowTimers(*GetWorld(), ListShownTimers());
	}
	AdvanceAirPatrols();
	// First, or another film would begin for a moment.
	FreeViewWithoutHQ();
	AdvanceFilms();
	if (GetForcedOutcome() != EWorldBuilderOutcome::Open)
	{
		EndMission(GetForcedOutcome());
		return;
	}
	const EWorldBuilderOutcome Outcome = GetOutcomeWithoutTriggers(PassedSeconds);
	if (Outcome == EWorldBuilderOutcome::Open)
	{
		return;
	}
	// A trigger above the one that decided the last objective has not seen that yet, and can have the words for the end.
	constexpr float NoTime = 0.f;
	LookByTriggers(NoTime);
	EndMission(GetForcedOutcome() != EWorldBuilderOutcome::Open ? GetForcedOutcome() : Outcome);
}

void UWorldBuilderMissionSubsystem::AdvanceAirPatrols()
{
	const UEnemyControllerSubsystem* const Registry = GetWorld()->GetSubsystem<UEnemyControllerSubsystem>();
	AEnemyController* const Enemy = IsValid(Registry) ? Registry->GetEnemyControllerForPlayer(GetEnemyPlayer()) : nullptr;
	M_AirPatrols.Advance(M_Document->Mission, Enemy, [this](const FVector2D& Place) { return GetStandingPlace(Place); });
}

void UWorldBuilderMissionSubsystem::FreeViewWithoutHQ()
{
	if (bM_IsCoop)
	{
		// Its director ends the match for both players.
		return;
	}
	const bool bHasHQ = IsValid(EnemyMissionPlayers::LivingHQ(this, WorldBuilderMissionPrivate::HumanPlayer));
	if (bM_HasSeenHQ && not bHasHQ)
	{
		// The game's own defeat comes in a moment. It cannot pause a match while the view is held.
		EndTakeovers();
	}
	bM_HasSeenHQ |= bHasHQ;
}

void UWorldBuilderMissionSubsystem::EndTakeovers()
{
	M_Films.EndAll(GetFilmMission());
	M_Screen.SetHasFilm(M_Films.GetIsPlaying());
	M_Screen.EndHolds(*GetWorld());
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
		// Its director takes the clock and the films off both screens.
		return;
	}
	M_Screen.HideCountdown();
	M_Screen.ShowTimers(*GetWorld(), {});
	EndTakeovers();
	const bool bIsWon = Outcome == EWorldBuilderOutcome::Won;
	for (int32 Index = 0; bIsWon && Index < M_Progress.Num(); ++Index)
	{
		const FWorldBuilderObjective& Objective = M_Document->Mission.Objectives[Index];
		const bool bStaysOpen = Objective.bIsBonus && Objective.GetCanBeDone();
		if (M_Progress[Index].Left <= FWorldBuilderObjectiveProgress::Done || bStaysOpen)
		{
			// Over already, never seen by the player, or a bonus that the player did not earn.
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
	Manager->TriggerVictoryWithReason(bShowBackToMenu, M_EndText.IsEmpty() ? LOCTEXT("VictoryReason", "All objectives completed")
		                                                   : FText::FromString(M_EndText));
}

void UWorldBuilderMissionSubsystem::LoseMission() const
{
	AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(Manager) || not IsValid(EnemyMissionPlayers::LivingHQ(this, WorldBuilderMissionPrivate::HumanPlayer)))
	{
		// Without a headquarters the game's own defeat is on its way.
		return;
	}
	if (M_EndText.IsEmpty())
	{
		Manager->TriggerDefeat(ERTSDefeatType::LostMainObjective);
		return;
	}
	Manager->TriggerDefeatWithReason(ERTSDefeatType::LostMainObjective, FText::FromString(M_EndText));
}

#undef LOCTEXT_NAMESPACE
