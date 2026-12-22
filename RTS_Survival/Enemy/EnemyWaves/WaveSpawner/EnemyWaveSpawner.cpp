// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyWaveSpawner.h"

#include "EngineUtils.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementShapesComponent.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/UnitGroupMiniMapMarker.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "UObject/ConstructorHelpers.h"

namespace EnemyWaveSpawnerConstants
{
	// The enemy controller and the game difficulty are set up during the first frames of a mission.
	constexpr float MinLaunchDelaySeconds = 0.2f;

	// Editor drawing.
	constexpr float SpawnPointRadius = 120.f;
	constexpr float SpawnPointStemHeight = 400.f;
	constexpr float WaypointRadius = 70.f;
	constexpr float PathLiftZ = 60.f;
	constexpr float PathThickness = 6.f;
	constexpr float OriginLinkThickness = 1.5f;
	constexpr float PatrolDashSize = 120.f;
	constexpr float GuardRingThickness = 2.f;
	constexpr float FinalDirectionLength = 900.f;
}

namespace
{
	FVector LiftPathPoint(const FVector& Point)
	{
		return Point + FVector(0.f, 0.f, EnemyWaveSpawnerConstants::PathLiftZ);
	}
}

AEnemyWaveSpawner::AEnemyWaveSpawner()
{
#if WITH_EDITORONLY_DATA
	struct FConstructorStatics
	{
		ConstructorHelpers::FObjectFinderOptional<UTexture2D> AttackSprite;
		ConstructorHelpers::FObjectFinderOptional<UTexture2D> PatrolSprite;

		FConstructorStatics()
			: AttackSprite(TEXT("/Engine/EditorResources/S_TargetPoint"))
			, PatrolSprite(TEXT("/Engine/EditorResources/S_NavP"))
		{
		}
	};
	static FConstructorStatics ConstructorStatics;
	M_AttackSprite = ConstructorStatics.AttackSprite.Get();
	M_PatrolSprite = ConstructorStatics.PatrolSprite.Get();
#endif
}

void AEnemyWaveSpawner::BeginPlay()
{
	Super::BeginPlay();
	if (Timing.bStartOnBeginPlay)
	{
		StartSpawner();
	}
}

void AEnemyWaveSpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_MinimapTimerHandle);
	}
	// Cleared first so the OnWaveEnded fired by StopWave does not broadcast OnSpawnerFinished during teardown.
	const int32 WaveIdToStop = M_ActiveWaveId;
	M_ActiveWaveId = INDEX_NONE;
	bM_IsRunning = false;
	// No validator here: the enemy controller may already be gone while the world tears down.
	AEnemyController* EnemyController = M_EnemyController.Get();
	if (WaveIdToStop != INDEX_NONE && IsValid(EnemyController))
	{
		EnemyController->StopWave(WaveIdToStop);
	}
	RemoveAllMinimapMarkers();
	Super::EndPlay(EndPlayReason);
}

// ------------------------------------------------------------------
// Start / stop
// ------------------------------------------------------------------

void AEnemyWaveSpawner::StartSpawner()
{
	if (bM_IsRunning)
	{
		return;
	}
	bM_IsRunning = true;
	bM_HasFinished = false;
	WaitForEnemyAI(FMath::Max(Timing.FirstWaveDelay, EnemyWaveSpawnerConstants::MinLaunchDelaySeconds));
}

void AEnemyWaveSpawner::StopSpawner()
{
	if (not bM_IsRunning)
	{
		return;
	}
	CancelWaitForEnemyAI();
	if (M_ActiveWaveId != INDEX_NONE && GetIsValidEnemyController())
	{
		// Fires OnWaveEnded, which finishes the spawner.
		M_EnemyController->StopWave(M_ActiveWaveId);
	}
	FinishSpawner();
}

AEnemyWaveSpawner* AEnemyWaveSpawner::FindEnemyWaveSpawner(const UObject* WorldContextObject,
                                                           const FName SpawnerIdToFind)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not IsValid(World) || SpawnerIdToFind.IsNone())
	{
		RTSFunctionLibrary::ReportError("FindEnemyWaveSpawner needs a valid world context and a spawner ID.");
		return nullptr;
	}
	for (TActorIterator<AEnemyWaveSpawner> It(World); It; ++It)
	{
		if (It->SpawnerId == SpawnerIdToFind)
		{
			return *It;
		}
	}
	RTSFunctionLibrary::ReportError("FindEnemyWaveSpawner found no wave spawner with ID: " + SpawnerIdToFind.ToString());
	return nullptr;
}

// ------------------------------------------------------------------
// Launch
// ------------------------------------------------------------------

void AEnemyWaveSpawner::OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty)
{
	if (not bM_IsRunning)
	{
		return;
	}
	if (not GetIsOwningBuildingAlive())
	{
		// The building was destroyed before this spawner started; its wave never comes.
		FinishSpawner();
		return;
	}
	LaunchWave(EnemyController, Difficulty);
}

void AEnemyWaveSpawner::OnEnemyAINeverReady()
{
	FinishSpawner();
}

bool AEnemyWaveSpawner::GetIsOwningBuildingAlive() const
{
	if (Ownership.WaveType == EEnemyWaveType::Wave_NoOwningBuilding)
	{
		return true;
	}
	// A destroyed building is nulled by garbage collection, so "not set" and "destroyed" look the same here;
	// a building that was never set is flagged on the spawner's editor label instead.
	return RTSFunctionLibrary::RTSIsValid(Ownership.OwningBuilding);
}

void AEnemyWaveSpawner::LaunchWave(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty)
{
	FAttackWaveRequest Request;
	if (not BuildWaveRequest(Difficulty, Request))
	{
		FinishSpawner();
		return;
	}
	M_EnemyController = EnemyController;
	M_ActiveWaveId = INDEX_NONE;
	M_UnitsPerWave = Request.WaveElements.Num();
	if (Timing.bAddsOwnWaveSupply)
	{
		TopUpOwnWaveSupply();
	}
	const int32 WaveId = EnemyController->StartWaveFromRequest(Request);
	if (WaveId == INDEX_NONE)
	{
		RTSFunctionLibrary::ReportError("Wave spawner " + GetName() + " could not start its wave; see the error above.");
		FinishSpawner();
		return;
	}
	if (not bM_IsRunning)
	{
		// The first iteration ran inside StartWaveFromRequest and already ended the wave.
		return;
	}
	M_ActiveWaveId = WaveId;
}

void AEnemyWaveSpawner::FinishSpawner()
{
	CancelWaitForEnemyAI();
	if (not bM_IsRunning)
	{
		return;
	}
	bM_IsRunning = false;
	bM_HasFinished = true;
	M_ActiveWaveId = INDEX_NONE;
	OnSpawnerFinished.Broadcast(this);
}

bool AEnemyWaveSpawner::BuildWaveRequest(const ERTSGameDifficulty Difficulty, FAttackWaveRequest& OutRequest)
{
	const TArray<FVector> WorldSpawnPoints = GetWorldPoints(SpawnPoints);
	if (WorldSpawnPoints.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Wave spawner " + GetName() + " has no spawn points.");
		return false;
	}
	OutRequest.WaveElements = BuildWaveElements(Difficulty, WorldSpawnPoints);
	if (OutRequest.WaveElements.IsEmpty())
	{
		// Allowed: a spawner may only have extra units for higher difficulties.
		UE_LOG(LogTemp, Log, TEXT("Wave spawner %s has no units on this difficulty; it does not spawn."), *GetName());
		return false;
	}
	BuildRequestTiming(OutRequest);
	BuildRequestMovement(GetWorldPoints(Waypoints), OutRequest);
	if (not RoadEntrySlots.IsEmpty())
	{
		if (WorldSpawnPoints.Num() != 1 || RoadEntrySlots.Num() < OutRequest.WaveElements.Num())
		{
			RTSFunctionLibrary::ReportError(GetName() + " needs one rally and a road entry per unit.");
			return false;
		}
		for (int32 Index = 0; Index < OutRequest.WaveElements.Num(); ++Index)
		{
			OutRequest.WaveElements[Index].RoadEntry = RoadEntrySlots[Index];
		}
		OutRequest.Waypoints.Insert(WorldSpawnPoints[0], 0);
		OutRequest.PatrolSettings.OverrideFirstPatrolPointIndex = 0;
	}
	if (not GetIsPatrol() && AttackSettings.bEndAtPlayerHQ)
	{
		AppendRouteToPlayerHQ(OutRequest);
	}
	BuildRequestOwnership(OutRequest);
	OutRequest.OnUnitsSpawned.BindUObject(this, &AEnemyWaveSpawner::HandleWaveUnitsSpawned);
	OutRequest.OnWaveEnded.BindUObject(this, &AEnemyWaveSpawner::HandleWaveEnded);
	return true;
}

void AEnemyWaveSpawner::BuildRequestTiming(FAttackWaveRequest& OutRequest) const
{
	switch (Timing.Repeat)
	{
	case EEnemyWaveSpawnerRepeat::Once:
		OutRequest.IterationCount = 1;
		break;
	case EEnemyWaveSpawnerRepeat::FixedCount:
		OutRequest.IterationCount = FMath::Max(Timing.WaveCount, 1);
		break;
	case EEnemyWaveSpawnerRepeat::Infinite:
		OutRequest.IterationCount = INDEX_NONE;
		break;
	}
	// The spawner already waited FirstWaveDelay before launching.
	OutRequest.FirstIterationDelay = 0.f;
	OutRequest.WaveInterval = Timing.WaveInterval;
	OutRequest.IntervalVarianceFraction = Timing.IntervalVarianceFraction;
}

void AEnemyWaveSpawner::BuildRequestMovement(const TArray<FVector>& WorldWaypoints, FAttackWaveRequest& OutRequest) const
{
	OutRequest.Waypoints = WorldWaypoints;
	if (Behaviour == EEnemyWaveSpawnerBehaviour::PatrolWave)
	{
		OutRequest.Movement = EAttackWaveMovement::RandomPatrolWithAttackMove;
		OutRequest.MaxFormationWidth = PatrolSettings.Formation.MaxFormationWidth;
		OutRequest.FormationOffsetMultiplier = PatrolSettings.Formation.FormationOffsetMultiplier;
		OutRequest.PatrolSettings = PatrolSettings.Patrol;
		return;
	}
	OutRequest.Movement = EAttackWaveMovement::AttackMove;
	OutRequest.MaxFormationWidth = AttackSettings.Formation.MaxFormationWidth;
	OutRequest.FormationOffsetMultiplier = AttackSettings.Formation.FormationOffsetMultiplier;
	OutRequest.AttackMoveSettings = AttackSettings.CombatSupport;
	OutRequest.FinalWaypointDirection = AttackSettings.FinalWaypointDirection;
	if (AttackSettings.bFaceAlongLastLeg && not WorldWaypoints.IsEmpty())
	{
		const FVector LegStart = WorldWaypoints.Num() >= 2 ? WorldWaypoints[WorldWaypoints.Num() - 2] : GetActorLocation();
		OutRequest.FinalWaypointDirection = FRotator(0.f, (WorldWaypoints.Last() - LegStart).Rotation().Yaw, 0.f);
	}
}

void AEnemyWaveSpawner::BuildRequestOwnership(FAttackWaveRequest& OutRequest) const
{
	OutRequest.WaveType = Ownership.WaveType;
	OutRequest.WaveCreator = Ownership.OwningBuilding.Get();
	OutRequest.PerAffectingBuildingTimerFraction = Ownership.PerDestroyedGeneratorIntervalFraction;
	for (AActor* Generator : Ownership.PowerGenerators)
	{
		// A generator destroyed before launch would fail the wave controller's validation of the whole wave.
		if (RTSFunctionLibrary::RTSIsValid(Generator))
		{
			OutRequest.WaveTimerAffectingBuildings.Add(Generator);
		}
	}
}

TArray<const TArray<FEnemyWaveSpawnerUnitEntry>*> AEnemyWaveSpawner::GetUnitListsForDifficulty(
	const ERTSGameDifficulty Difficulty) const
{
	FRTSGameDifficulty GameDifficulty;
	GameDifficulty.DifficultyLevel = Difficulty;
	TArray<const TArray<FEnemyWaveSpawnerUnitEntry>*> UnitLists = {&Units.BaseUnits};
	if (GameDifficulty.IsNormalOrHigher())
	{
		UnitLists.Add(&Units.ExtraUnitsNormal);
	}
	if (GameDifficulty.IsHardOrHigher())
	{
		UnitLists.Add(&Units.ExtraUnitsHard);
	}
	// Ironman is above Brutal, so it gets the Brutal extras too.
	if (GameDifficulty.IsBrutalOrHigher())
	{
		UnitLists.Add(&Units.ExtraUnitsBrutal);
	}
	return UnitLists;
}

TArray<FAttackWaveElement> AEnemyWaveSpawner::BuildWaveElements(
	const ERTSGameDifficulty Difficulty,
	const TArray<FVector>& WorldSpawnPoints) const
{
	TArray<FAttackWaveElement> Elements;
	TArray<int32> UsesPerSpawnPoint;
	UsesPerSpawnPoint.Init(0, WorldSpawnPoints.Num());
	int32 NextSpreadPoint = 0;
	const TArray<const TArray<FEnemyWaveSpawnerUnitEntry>*> UnitLists = GetUnitListsForDifficulty(Difficulty);
	for (const TArray<FEnemyWaveSpawnerUnitEntry>* UnitList : UnitLists)
	{
		for (const FEnemyWaveSpawnerUnitEntry& Entry : *UnitList)
		{
			AppendEntryElements(Entry, WorldSpawnPoints, UsesPerSpawnPoint, NextSpreadPoint, Elements);
		}
	}
	return Elements;
}

void AEnemyWaveSpawner::AppendEntryElements(
	const FEnemyWaveSpawnerUnitEntry& Entry,
	const TArray<FVector>& WorldSpawnPoints,
	TArray<int32>& InOutUsesPerSpawnPoint,
	int32& InOutNextSpreadPoint,
	TArray<FAttackWaveElement>& OutElements) const
{
	if (not EnemyPlacement::GetAreUnitsSet(Entry.UnitOptions) || WorldSpawnPoints.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Wave spawner " + GetName() + " has a unit entry with no or unpicked units; skipped.");
		return;
	}
	const bool bHasFixedPoint = WorldSpawnPoints.IsValidIndex(Entry.SpawnPointIndex);
	if (not bHasFixedPoint && Entry.SpawnPointIndex != INDEX_NONE)
	{
		RTSFunctionLibrary::ReportError("Wave spawner " + GetName() + " has a unit entry with spawn point index " +
			FString::FromInt(Entry.SpawnPointIndex) + " that does not exist; its units are spread instead.");
	}
	for (int32 UnitIndex = 0; UnitIndex < Entry.Count; ++UnitIndex)
	{
		int32 PointIndex = Entry.SpawnPointIndex;
		if (not bHasFixedPoint)
		{
			PointIndex = InOutNextSpreadPoint % WorldSpawnPoints.Num();
			InOutNextSpreadPoint++;
		}
		FAttackWaveElement Element;
		Element.UnitOptions = EnemyPlacement::ToTrainingOptions(Entry.UnitOptions);
		Element.SpawnLocation = GetSpreadSpawnLocation(WorldSpawnPoints[PointIndex], InOutUsesPerSpawnPoint[PointIndex]);
		InOutUsesPerSpawnPoint[PointIndex]++;
		OutElements.Add(Element);
	}
}

FVector AEnemyWaveSpawner::GetSpreadSpawnLocation(const FVector& SpawnPoint, const int32 UseIndex) const
{
	return EnemyPlacement::ProjectToNavigationIfPossible(GetWorld(),
	                                                     SpawnPoint + EnemyPlacement::GetRingSpreadOffset(UseIndex));
}

bool AEnemyWaveSpawner::GetIsValidEnemyController() const
{
	if (M_EnemyController.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_EnemyController",
		"AEnemyWaveSpawner::GetIsValidEnemyController",
		this);
	return false;
}

// ------------------------------------------------------------------
// Wave callbacks
// ------------------------------------------------------------------

void AEnemyWaveSpawner::HandleWaveUnitsSpawned(const int32 WaveId, const TArray<AActor*>& SpawnedUnits)
{
	if (M_ActiveWaveId != INDEX_NONE && WaveId != M_ActiveWaveId)
	{
		return;
	}
	M_SpawnedWaveCount++;
	for (AActor* SpawnedUnit : SpawnedUnits)
	{
		if (IsValid(SpawnedUnit))
		{
			M_SpawnedUnits.Add(SpawnedUnit);
		}
	}
	if (Minimap.bShowOnMinimap)
	{
		AddMinimapMarker(SpawnedUnits);
	}
	if (GetShouldInfantryFleeWhenVehiclesLost())
	{
		WatchPatrolForVehicleLoss(SpawnedUnits);
	}
	if (GetIsPatrol() && bM_PatrolsAttack)
	{
		// The alarm already went: a patrol spawned now goes straight for the target.
		SendUnitsToAttack(SpawnedUnits, M_PatrolAttackTarget);
	}
	if (Timing.bAddsOwnWaveSupply && Timing.Repeat != EEnemyWaveSpawnerRepeat::Once)
	{
		// Supply for the next wave; the units of this one hold theirs until they die.
		TopUpOwnWaveSupply();
	}
	OnWaveUnitsSpawned.Broadcast(this, SpawnedUnits);
}

bool AEnemyWaveSpawner::GetShouldInfantryFleeWhenVehiclesLost() const
{
	return GetIsPatrol() ? PatrolSettings.bInfantryFleesWhenVehiclesLost : AttackSettings.bInfantryFleesWhenVehiclesLost;
}

void AEnemyWaveSpawner::TopUpOwnWaveSupply() const
{
	AEnemyController* EnemyController = M_EnemyController.Get();
	if (not IsValid(EnemyController) || M_UnitsPerWave <= 0)
	{
		return;
	}
	const int32 Missing = M_UnitsPerWave - EnemyController->GetEnemyWaveSupply();
	if (Missing > 0)
	{
		EnemyController->AddToWaveSupply(Missing);
	}
}

void AEnemyWaveSpawner::AppendRouteToPlayerHQ(FAttackWaveRequest& OutRequest) const
{
	FVector HQLocation;
	if (not FEnemyAttackRoute::FindPlayerHQLocation(this, HQLocation, M_SpawnedWaveCount, GetEnemyPlayer()))
	{
		UE_LOG(LogTemp, Warning, TEXT("Wave spawner %s: no player HQ when the wave launched; it stops at its last "
			       "waypoint."), *GetName());
		return;
	}
	const FVector From = OutRequest.Waypoints.IsEmpty()
		                     ? GetSpawnCentre(GetWorldPoints(SpawnPoints))
		                     : OutRequest.Waypoints.Last();
	const TArray<FVector> Route = FEnemyAttackRoute::BuildLeggedRoute(
		this, From, HQLocation, EnemyAttackRouteConstants::DefaultMaxLegLength, AttackSettings.StagingDistanceBeforeHQ);
	OutRequest.Waypoints.Append(Route);
	if (AttackSettings.bFaceAlongLastLeg && OutRequest.Waypoints.Num() >= 2)
	{
		const FVector LegStart = OutRequest.Waypoints[OutRequest.Waypoints.Num() - 2];
		OutRequest.FinalWaypointDirection = FRotator(0.f, (OutRequest.Waypoints.Last() - LegStart).Rotation().Yaw, 0.f);
	}
}

void AEnemyWaveSpawner::SetTiming(const FEnemyWaveSpawnerTiming& NewTiming)
{
	if (bM_IsRunning)
	{
		RTSFunctionLibrary::ReportError("SetTiming on wave spawner " + SpawnerId.ToString() +
			" while it runs; the running wave keeps its old pace.");
	}
	Timing = NewTiming;
}

int32 AEnemyWaveSpawner::SendPatrolsToAttack(const FVector TargetLocation)
{
	if (not GetIsPatrol())
	{
		return 0;
	}
	bM_PatrolsAttack = true;
	M_PatrolAttackTarget = TargetLocation;
	return SendUnitsToAttack(GetLivingNotFleeingSpawnedUnits(), TargetLocation);
}

int32 AEnemyWaveSpawner::SendUnitsToAttack(const TArray<AActor*>& UnitsToSend, const FVector& TargetLocation) const
{
	if (UnitsToSend.IsEmpty() || not GetIsValidEnemyController())
	{
		return 0;
	}
	// The attack defaults (fight up to 30 s at a waypoint) also hold on a patrol spawner, whose own patrol settings
	// never wait at a point.
	return M_EnemyController->SendUnitsToAttackLocation(UnitsToSend, TargetLocation, AttackSettings.CombatSupport,
	                                                    AttackSettings.Formation.MaxFormationWidth,
	                                                    AttackSettings.Formation.FormationOffsetMultiplier);
}

int32 AEnemyWaveSpawner::SendAllPatrolsToAttack(const UObject* WorldContextObject, const FVector TargetLocation)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("SendAllPatrolsToAttack needs a valid world context.");
		return 0;
	}
	int32 UnitsSent = 0;
	for (TActorIterator<AEnemyWaveSpawner> It(World); It; ++It)
	{
		AEnemyWaveSpawner* Spawner = *It;
		if (IsValid(Spawner) && Spawner->GetIsPatrol())
		{
			UnitsSent += Spawner->SendPatrolsToAttack(TargetLocation);
		}
	}
	return UnitsSent;
}

void AEnemyWaveSpawner::SetUnits(const FEnemyWaveSpawnerUnits& NewUnits)
{
	if (bM_IsRunning)
	{
		RTSFunctionLibrary::ReportError("SetUnits on wave spawner " + SpawnerId.ToString() +
			" while it runs; the new units apply from the next wave.");
	}
	Units = NewUnits;
}

int32 AEnemyWaveSpawner::GetLivingSpawnedUnitCount() const
{
	int32 LivingCount = 0;
	for (const TWeakObjectPtr<AActor>& SpawnedUnit : M_SpawnedUnits)
	{
		if (UEnemyFallbackSubsystem::GetIsUnitActorAlive(SpawnedUnit.Get()))
		{
			++LivingCount;
		}
	}
	// Released units fight elsewhere but are still this spawner's (the Berlin patrol counter reads this).
	for (const TWeakObjectPtr<AActor>& ReleasedUnit : M_ReleasedUnits)
	{
		if (UEnemyFallbackSubsystem::GetIsUnitActorAlive(ReleasedUnit.Get()))
		{
			++LivingCount;
		}
	}
	return LivingCount;
}

TArray<AActor*> AEnemyWaveSpawner::ReleaseLivingUnitsForExternalControl()
{
	const TArray<AActor*> UnitsToRelease = GetLivingNotFleeingSpawnedUnits();
	if (UnitsToRelease.IsEmpty())
	{
		return UnitsToRelease;
	}
	TSet<AActor*> ReleasedSet;
	for (AActor* UnitToRelease : UnitsToRelease)
	{
		ReleasedSet.Add(UnitToRelease);
	}
	M_SpawnedUnits.RemoveAll([&ReleasedSet](const TWeakObjectPtr<AActor>& SpawnedUnit)
	{
		return ReleasedSet.Contains(SpawnedUnit.Get());
	});
	for (AActor* ReleasedUnit : UnitsToRelease)
	{
		M_ReleasedUnits.Add(ReleasedUnit);
	}
	DetachUnitsFromEnemyAI(UnitsToRelease);
	return UnitsToRelease;
}

void AEnemyWaveSpawner::DetachUnitsFromEnemyAI(const TArray<AActor*>& UnitsToDetach) const
{
	if (not GetIsValidEnemyController())
	{
		return;
	}
	TArray<ASquadController*> SquadControllers;
	TArray<ATankMaster*> TankMasters;
	for (AActor* Unit : UnitsToDetach)
	{
		if (ASquadController* SquadController = Cast<ASquadController>(Unit))
		{
			SquadControllers.Add(SquadController);
		}
		else if (ATankMaster* TankMaster = Cast<ATankMaster>(Unit))
		{
			TankMasters.Add(TankMaster);
		}
	}
	if (UEnemyFormationController* FormationController = M_EnemyController->GetEnemyFormationController())
	{
		FormationController->RemoveUnitsFromAnyFormation(SquadControllers, TankMasters);
	}
	if (UEnemyDirectControlComponent* DirectControl = M_EnemyController->GetEnemyDirectControlComponent())
	{
		DirectControl->DeregisterDirectControlUnits(UnitsToDetach);
	}
}

int32 AEnemyWaveSpawner::ConvergeOnAlarm(const FVector AlarmLocation, const float CombatSecondsBeforeReturn,
                                         const float CombatCheckDelaySeconds)
{
	if (not GetIsPatrol())
	{
		RTSFunctionLibrary::ReportError("ConvergeOnAlarm on wave spawner " + GetName() +
			", which is an attack wave; only patrol waves answer an alarm.");
		return 0;
	}
	const TArray<AActor*> UnitsToSend = GetLivingNotFleeingSpawnedUnits();
	if (UnitsToSend.IsEmpty())
	{
		// Not spawned yet, or every unit is dead or fleeing: nothing to send.
		return 0;
	}
	if (not GetIsValidEnemyController())
	{
		return 0;
	}
	return M_EnemyController->ConvergePatrolFormationsOnLocation(UnitsToSend, AlarmLocation,
	                                                              CombatSecondsBeforeReturn, CombatCheckDelaySeconds);
}

int32 AEnemyWaveSpawner::ConvergeAllPatrolsOnAlarm(const UObject* WorldContextObject, const FVector AlarmLocation,
                                                   const float CombatSecondsBeforeReturn,
                                                   const float CombatCheckDelaySeconds)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("ConvergeAllPatrolsOnAlarm needs a valid world context.");
		return 0;
	}
	int32 UnitsSent = 0;
	for (TActorIterator<AEnemyWaveSpawner> It(World); It; ++It)
	{
		AEnemyWaveSpawner* Spawner = *It;
		if (not IsValid(Spawner) || not Spawner->GetIsPatrol())
		{
			continue;
		}
		UnitsSent += Spawner->ConvergeOnAlarm(AlarmLocation, CombatSecondsBeforeReturn, CombatCheckDelaySeconds);
	}
	return UnitsSent;
}

TArray<AActor*> AEnemyWaveSpawner::GetLivingNotFleeingSpawnedUnits() const
{
	const UEnemyFallbackSubsystem* FallbackSubsystem = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this);
	TArray<AActor*> LivingUnits;
	for (const TWeakObjectPtr<AActor>& SpawnedUnit : M_SpawnedUnits)
	{
		AActor* UnitActor = SpawnedUnit.Get();
		if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(UnitActor))
		{
			continue;
		}
		if (IsValid(FallbackSubsystem) && FallbackSubsystem->GetIsFleeing(UnitActor))
		{
			continue;
		}
		LivingUnits.Add(UnitActor);
	}
	return LivingUnits;
}

void AEnemyWaveSpawner::WatchPatrolForVehicleLoss(const TArray<AActor*>& SpawnedUnits) const
{
	UEnemyFallbackSubsystem* FallbackSubsystem = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this);
	if (not IsValid(FallbackSubsystem))
	{
		return;
	}
	FallbackSubsystem->WatchVehicleEscortedGroup(SpawnedUnits);
}

void AEnemyWaveSpawner::HandleWaveEnded(const int32 WaveId)
{
	// M_ActiveWaveId is still INDEX_NONE when the first iteration ends the wave inside StartWaveFromRequest.
	if (M_ActiveWaveId != INDEX_NONE && WaveId != M_ActiveWaveId)
	{
		return;
	}
	M_ActiveWaveId = INDEX_NONE;
	FinishSpawner();
}

// ------------------------------------------------------------------
// Minimap
// ------------------------------------------------------------------

void AEnemyWaveSpawner::AddMinimapMarker(const TArray<AActor*>& SpawnedUnits)
{
	FEnemyWaveSpawnerMinimapMarker Marker;
	for (AActor* Unit : SpawnedUnits)
	{
		if (IsValid(Unit))
		{
			Marker.Units.Add(Unit);
		}
	}
	if (not RTSUnitGroupMiniMapMarker::UpdateFromUnits(Marker.Units, Marker.Location, Marker.HeadingAnchor,
	                                                   Marker.HeadingYaw))
	{
		return;
	}
	Marker.HeadingAnchor = Marker.Location;
	const TArray<FVector> WorldWaypoints = GetWorldPoints(Waypoints);
	if (not WorldWaypoints.IsEmpty())
	{
		Marker.HeadingYaw = (WorldWaypoints[0] - Marker.Location).Rotation().Yaw;
	}
	const FString IdBase = SpawnerId.IsNone() ? GetName() : SpawnerId.ToString();
	Marker.IconId = FName(*FString::Printf(TEXT("WaveSpawner_%s_%d"), *IdBase, M_NextMarkerIndex++));
	RTSUnitGroupMiniMapMarker::AddIcons(this, Marker.IconId, Marker.Location, Marker.HeadingYaw, Minimap.HeadingIcon,
	                                    Minimap.BadgeIcon);
	M_MinimapMarkers.Add(Marker);
	EnsureMinimapTimer();
}

void AEnemyWaveSpawner::EnsureMinimapTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || World->GetTimerManager().IsTimerActive(M_MinimapTimerHandle))
	{
		return;
	}
	TWeakObjectPtr<AEnemyWaveSpawner> WeakThis(this);
	World->GetTimerManager().SetTimer(M_MinimapTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->UpdateMinimapMarkers();
		}
	}), RTSUnitGroupMiniMapMarker::UpdateIntervalSeconds, true);
}

void AEnemyWaveSpawner::UpdateMinimapMarkers()
{
	for (int32 MarkerIndex = M_MinimapMarkers.Num() - 1; MarkerIndex >= 0; --MarkerIndex)
	{
		FEnemyWaveSpawnerMinimapMarker& Marker = M_MinimapMarkers[MarkerIndex];
		if (RTSUnitGroupMiniMapMarker::UpdateFromUnits(Marker.Units, Marker.Location, Marker.HeadingAnchor,
		                                               Marker.HeadingYaw))
		{
			RTSUnitGroupMiniMapMarker::MoveIcons(this, Marker.IconId, Marker.Location, Marker.HeadingYaw);
			continue;
		}
		RTSUnitGroupMiniMapMarker::RemoveIcons(this, Marker.IconId);
		M_MinimapMarkers.RemoveAt(MarkerIndex);
	}
	if (M_MinimapMarkers.IsEmpty())
	{
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_MinimapTimerHandle);
		}
	}
}

void AEnemyWaveSpawner::RemoveAllMinimapMarkers()
{
	for (const FEnemyWaveSpawnerMinimapMarker& Marker : M_MinimapMarkers)
	{
		RTSUnitGroupMiniMapMarker::RemoveIcons(this, Marker.IconId);
	}
	M_MinimapMarkers.Empty();
}

// ------------------------------------------------------------------
// Editor
// ------------------------------------------------------------------

FColor AEnemyWaveSpawner::GetPlacementColor() const
{
	return GetIsPatrol() ? EnemyPlacementColors::PatrolWave : EnemyPlacementColors::AttackWave;
}

FString AEnemyWaveSpawner::GetPlacementKindName() const
{
	return GetIsPatrol() ? TEXT("PATROL") : TEXT("ATTACK");
}

UTexture2D* AEnemyWaveSpawner::GetEditorSpriteTexture() const
{
#if WITH_EDITORONLY_DATA
	return GetIsPatrol() ? M_PatrolSprite.Get() : M_AttackSprite.Get();
#else
	return nullptr;
#endif
}

FString AEnemyWaveSpawner::GetConfigurationProblem() const
{
	if (SpawnPoints.IsEmpty())
	{
		return TEXT("no spawn points");
	}
	if (Units.BaseUnits.IsEmpty() && Units.ExtraUnitsNormal.IsEmpty() && Units.ExtraUnitsHard.IsEmpty()
		&& Units.ExtraUnitsBrutal.IsEmpty())
	{
		return TEXT("no units");
	}
	if (GetHasUnsetUnitEntry())
	{
		return TEXT("unit entry with no unit picked");
	}
	if (GetIsPatrol() && Waypoints.Num() < 2)
	{
		return TEXT("patrol needs 2+ waypoints");
	}
	if (Waypoints.IsEmpty())
	{
		return TEXT("no waypoints");
	}
	if (Ownership.WaveType == EEnemyWaveType::Wave_None)
	{
		return TEXT("wave type None");
	}
	if (Ownership.WaveType != EEnemyWaveType::Wave_NoOwningBuilding && Ownership.OwningBuilding == nullptr)
	{
		return TEXT("no owning building");
	}
	return FString();
}

bool AEnemyWaveSpawner::GetHasUnsetUnitEntry() const
{
	const TArray<FEnemyWaveSpawnerUnitEntry>* UnitLists[] = {
		&Units.BaseUnits, &Units.ExtraUnitsNormal, &Units.ExtraUnitsHard, &Units.ExtraUnitsBrutal
	};
	for (const TArray<FEnemyWaveSpawnerUnitEntry>* UnitList : UnitLists)
	{
		for (const FEnemyWaveSpawnerUnitEntry& Entry : *UnitList)
		{
			if (not EnemyPlacement::GetAreUnitsSet(Entry.UnitOptions))
			{
				return true;
			}
		}
	}
	return false;
}

FVector AEnemyWaveSpawner::GetSpawnCentre(const TArray<FVector>& WorldSpawnPoints) const
{
	if (WorldSpawnPoints.IsEmpty())
	{
		return GetActorLocation();
	}
	FVector Sum = FVector::ZeroVector;
	for (const FVector& Point : WorldSpawnPoints)
	{
		Sum += Point;
	}
	return Sum / WorldSpawnPoints.Num();
}

void AEnemyWaveSpawner::BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const
{
	const TArray<FVector> WorldSpawnPoints = GetWorldPoints(SpawnPoints);
	const TArray<FVector> WorldWaypoints = GetWorldPoints(Waypoints);
	AddSpawnPointShapes(WorldSpawnPoints, OutSummary, OutDetail);
	if (GetIsPatrol())
	{
		AddPatrolLoopShapes(WorldSpawnPoints, WorldWaypoints, OutSummary, OutDetail);
		return;
	}
	AddAttackPathShapes(WorldSpawnPoints, WorldWaypoints, OutSummary, OutDetail);
}

void AEnemyWaveSpawner::AddSpawnPointShapes(const TArray<FVector>& WorldSpawnPoints, FEnemyPlacementShapes& OutSummary,
                                            FEnemyPlacementShapes& OutDetail) const
{
	using namespace EnemyWaveSpawnerConstants;
	const FColor Color = GetPlacementColor();
	for (const FVector& SpawnPoint : WorldSpawnPoints)
	{
		OutSummary.Spheres.Emplace(SpawnPointRadius, SpawnPoint, FLinearColor(Color));
		OutSummary.Lines.Emplace(SpawnPoint, SpawnPoint + FVector(0.f, 0.f, SpawnPointStemHeight), Color,
		                         PathThickness);
		OutDetail.Lines.Emplace(GetActorLocation(), SpawnPoint, Color, OriginLinkThickness);
	}
}

void AEnemyWaveSpawner::AddAttackPathShapes(const TArray<FVector>& WorldSpawnPoints,
                                            const TArray<FVector>& WorldWaypoints, FEnemyPlacementShapes& OutSummary,
                                            FEnemyPlacementShapes& OutDetail) const
{
	using namespace EnemyWaveSpawnerConstants;
	const FColor Color = GetPlacementColor();
	FVector Previous = GetSpawnCentre(WorldSpawnPoints);
	for (const FVector& Waypoint : WorldWaypoints)
	{
		OutSummary.ArrowLines.Emplace(LiftPathPoint(Previous), LiftPathPoint(Waypoint), Color);
		OutSummary.Lines.Emplace(LiftPathPoint(Previous), LiftPathPoint(Waypoint), Color, PathThickness);
		OutDetail.Spheres.Emplace(WaypointRadius, Waypoint, FLinearColor(Color),
		                          FDebugRenderSceneProxy::EDrawType::WireMesh);
		Previous = Waypoint;
	}
	if (WorldWaypoints.IsEmpty())
	{
		return;
	}
	FAttackWaveRequest DirectionRequest;
	BuildRequestMovement(WorldWaypoints, DirectionRequest);
	const FVector Final = LiftPathPoint(WorldWaypoints.Last());
	OutDetail.ArrowLines.Emplace(Final, Final + DirectionRequest.FinalWaypointDirection.Vector() * FinalDirectionLength,
	                             EnemyPlacementColors::Facing);
}

void AEnemyWaveSpawner::AddPatrolLoopShapes(const TArray<FVector>& WorldSpawnPoints,
                                            const TArray<FVector>& WorldWaypoints, FEnemyPlacementShapes& OutSummary,
                                            FEnemyPlacementShapes& OutDetail) const
{
	using namespace EnemyWaveSpawnerConstants;
	const FColor Color = GetPlacementColor();
	if (not WorldWaypoints.IsEmpty())
	{
		// The patrol walks from its spawn to its first point; the points are then visited at random.
		OutDetail.ArrowLines.Emplace(LiftPathPoint(GetSpawnCentre(WorldSpawnPoints)),
		                             LiftPathPoint(WorldWaypoints[0]), Color);
	}
	const float GuardRadius = PatrolSettings.Patrol.GuardSphereRadius;
	for (int32 PointIndex = 0; PointIndex < WorldWaypoints.Num(); ++PointIndex)
	{
		const FVector& Point = WorldWaypoints[PointIndex];
		const FVector& Next = WorldWaypoints[(PointIndex + 1) % WorldWaypoints.Num()];
		if (WorldWaypoints.Num() > 1)
		{
			OutSummary.DashedLines.Emplace(LiftPathPoint(Point), LiftPathPoint(Next), Color, PatrolDashSize);
		}
		OutSummary.Spheres.Emplace(WaypointRadius, Point, FLinearColor(Color),
		                           FDebugRenderSceneProxy::EDrawType::WireMesh);
		OutDetail.AddCircle(LiftPathPoint(Point), GuardRadius, Color, GuardRingThickness);
	}
}
