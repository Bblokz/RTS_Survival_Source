// Copyright (C) Bas Blokzijl - All rights reserved.


#include "EnemyFormationController.h"

#include "DrawDebugHelpers.h"
#include "NavigationSystem.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/Enemy/EnemyAISettings/EnemyAISettings.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyOrderQueueHelpers.h"
#include "RTS_Survival/Game/Coop/Enemy/Claims/CoopVehicleRescue.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace EnemyFormationVehicles
{
	/** @return True when the unit is a vehicle that queues behind other vehicles; it will drive on by itself. */
	bool GetIsWaitingForVehicles(const AActor* UnitActor)
	{
		const ATankMaster* Tank = Cast<ATankMaster>(UnitActor);
		const AAITankMaster* TankController = IsValid(Tank) ? Tank->GetAIController() : nullptr;
		const UTrackPathFollowingComponent* PathFollowing = IsValid(TankController)
			                                                    ? Cast<UTrackPathFollowingComponent>(
				                                                    TankController->GetPathFollowingComponent())
			                                                    : nullptr;
		return IsValid(PathFollowing) && PathFollowing->GetIsWaitingForVehicles();
	}

	/** @return False when putting a vehicle there would land it inside another hull; always true for other units. */
	bool GetIsClearOfVehicles(const AActor* UnitActor, const FVector& Location)
	{
		const ATankMaster* Tank = Cast<ATankMaster>(UnitActor);
		const UWorld* World = IsValid(Tank) ? Tank->GetWorld() : nullptr;
		const URTSVehicleAvoidanceSubsystem* AvoidanceSubsystem = IsValid(World)
			                                                         ? World->GetSubsystem<URTSVehicleAvoidanceSubsystem>()
			                                                         : nullptr;
		if (not IsValid(AvoidanceSubsystem))
		{
			return true;
		}
		return AvoidanceSubsystem->GetIsLocationFreeForVehicle(Location, Tank);
	}
}

namespace EnemyFormationConstants
{
	const int32 HowOftenTickStuckUnitTillTeleport = 1;
	// A vehicle with an open way first gets its order again; after this many checks it is put past what blocks it.
	const int32 StuckCountsUntilStepOn = 4;
	// A tank can keep turning and shuffling at its spot without its move ever ending; after this long it has arrived.
	const float AtSpotRangeCm = 800.f;
	const float AtSpotSecondsUntilArrived = 20.f;
	const float SquarredDistanceDeltaConsiderStuck = 90000.f; // ~300cm
	const float TeleportXYRange = 225.f;
	const float TeleportSideRange = 300.f;
	const float TeleportDegreesRange = 20.f;
	const float TeleportSquadUnitsUnStuckHeight = 100.f;
	// WARNING; multiplied by 5 if previous teleport attempts failed; do not make this too high.
	const float FindTeleportLocationProjectionExtent = 0.2f;
	const int32 TeleportProjectionAttempts = 8;
	const int32 GuardProjectionAttempts = 6;
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	const int32 ShippingTestMaxFormationProgressHistory = 512;
#endif
}

namespace EnemyFormationWaitLogConstants
{
	// An attack-move formation still short of a waypoint this long after first being seen waiting gets a warning,
	// repeated at this interval while it keeps waiting.
	constexpr float WaitSecondsBeforeWarning = 60.f;
}

namespace EnemyFormationAlarmConvergeConstants
{
	// A formation that arrived and met nobody searches this long at the alarm location before it returns.
	constexpr float ArrivedWithoutCombatLingerSeconds = 30.f;
	// Cap on reaching the alarm location without any combat: this plus the travel time at the slow speed below.
	constexpr float BaseMaxSecondsWithoutCombat = 60.f;
	// Roughly walking infantry; slower units are covered by the base seconds above.
	constexpr float AssumedSlowUnitSpeedCmPerSecond = 250.f;
}

UEnemyFormationController::UEnemyFormationController()
{
	PrimaryComponentTick.bCanEverTick = false;
	CacheGenerationSeedFromGameInstance();
}

void UEnemyFormationController::InitFormationController(AEnemyController* EnemyController)
{
	M_EnemyController = EnemyController;
	CacheGenerationSeedFromGameInstance();
}

void UEnemyFormationController::MoveFormationToLocation(TArray<ASquadController*> SquadControllers,
                                                        TArray<ATankMaster*> TankMasters,
                                                        const TArray<FVector>& Waypoints,
                                                        const FRotator& FinalWaypointDirection, int32 MaxFormationWidth,
                                                        const float FormationOffsetMlt,
                                                        const FVector& AverageSpawnLocation)
{
	if (not EnsureFormationRequestIsValid(SquadControllers, TankMasters, MaxFormationWidth))
	{
		return;
	}

	// 1) Build a fresh FormationData
	FFormationData NewFormation;
	const int32 FormationID = GenerateUniqueFormationID();
	NewFormation.FormationID = FormationID;
	NewFormation.AverageSpawnLocation = AverageSpawnLocation;
	// Set up the waypoints and the direction of one waypoint to the next so we know how to use the offset vector for
	// formation calculations.
	InitWaypointsAndDirections(NewFormation, FinalWaypointDirection, Waypoints);

	// For each unit store their formation radius.
	TMap<TWeakInterfacePtr<ICommands>, float> MapGuidToFormationRadius;
	for (auto EachSquad : SquadControllers)
	{
		if (not IsValid(EachSquad))
		{
			continue;
		}
		MapGuidToFormationRadius.Add(EachSquad, ExtractFormationRadiusForUnit(EachSquad));
	}
	for (auto EachTank : TankMasters)
	{
		if (not IsValid(EachTank))
		{
			continue;
		}
		MapGuidToFormationRadius.Add(EachTank, ExtractFormationRadiusForUnit(EachTank));
	}

	// 3) Compute offsets & kick off movement
	InitFormationOffsets(NewFormation, MapGuidToFormationRadius, MaxFormationWidth, FormationOffsetMlt);
	// 4) Save the formation data and start the movement.
	SaveNewFormation(NewFormation);
	StartFormationMovement(NewFormation);
}

void UEnemyFormationController::MoveAttackMoveFormationToLocation(
	TArray<ASquadController*> SquadControllers,
	TArray<ATankMaster*> TankMasters,
	const TArray<FVector>& Waypoints,
	const FRotator& FinalWaypointDirection,
	int32 MaxFormationWidth,
	const float FormationOffsetMlt,
	const FAttackMoveWaveSettings& AttackMoveSettings,
	const FVector& AverageSpawnLocation)
{
	if (not EnsureFormationRequestIsValid(SquadControllers, TankMasters, MaxFormationWidth))
	{
		return;
	}

	FFormationData NewFormation;
	const int32 FormationID = GenerateUniqueFormationID();
	NewFormation.FormationID = FormationID;
	NewFormation.AttackMoveSettings = AttackMoveSettings;
	NewFormation.bIsAttackMoveFormation = true;
	NewFormation.AverageSpawnLocation = AverageSpawnLocation;

	InitWaypointsAndDirections(NewFormation, FinalWaypointDirection, Waypoints);

	// Mission groups bypass the wave spawner. Both paths have initialized acquisition components here.
	TMap<TWeakInterfacePtr<ICommands>, float> MapGuidToFormationRadius;
	for (auto EachSquad : SquadControllers)
	{
		if (not IsValid(EachSquad))
		{
			continue;
		}
		EachSquad->SetAggroStance(ERTSAggroBehaviour::Stance_Aggressive);
		MapGuidToFormationRadius.Add(EachSquad, ExtractFormationRadiusForUnit(EachSquad));
	}
	for (auto EachTank : TankMasters)
	{
		if (not IsValid(EachTank))
		{
			continue;
		}
		EachTank->SetAggroStance(ERTSAggroBehaviour::Stance_Aggressive);
		MapGuidToFormationRadius.Add(EachTank, ExtractFormationRadiusForUnit(EachTank));
	}

	InitFormationOffsets(NewFormation, MapGuidToFormationRadius, MaxFormationWidth, FormationOffsetMlt);
	SaveNewFormation(NewFormation);
	StartFormationMovement(NewFormation);
}

void UEnemyFormationController::MoveRandomPatrolWithAttackMoveFormation(
	TArray<ASquadController*> SquadControllers,
	TArray<ATankMaster*> TankMasters,
	const TArray<FVector>& PatrolPoints,
	const int32 OverrideFirstPatrolPointIndex,
	const int32 AmountIterationsAtPatrolPoint,
	const float GuardTimePerPatrolPointIteration,
	const float GuardSphereRadius,
	int32 MaxFormationWidth,
	const float FormationOffsetMlt,
	const FAttackMoveWaveSettings& AttackMoveSettings,
	const FVector& AverageSpawnLocation)
{
	if (not EnsureFormationRequestIsValid(SquadControllers, TankMasters, MaxFormationWidth))
	{
		return;
	}
	if (PatrolPoints.Num() < 2)
	{
		RTSFunctionLibrary::ReportError("Random patrol with attack move requires at least two patrol points.");
		return;
	}

	FFormationData NewFormation;
	const int32 FormationID = GenerateUniqueFormationID();
	NewFormation.FormationID = FormationID;
	NewFormation.AttackMoveSettings = AttackMoveSettings;
	NewFormation.bIsAttackMoveFormation = true;
	NewFormation.bIsRandomPatrolWithAttackMoveFormation = true;
	NewFormation.AverageSpawnLocation = AverageSpawnLocation;
	NewFormation.M_RandomPatrolWithAttackMoveState.M_PatrolPoints = PatrolPoints;
	NewFormation.M_RandomPatrolWithAttackMoveState.M_Settings.OverrideFirstPatrolPointIndex = OverrideFirstPatrolPointIndex;
	NewFormation.M_RandomPatrolWithAttackMoveState.M_Settings.AmountIterationsAtPatrolPoint = FMath::Max(
		AmountIterationsAtPatrolPoint,
		0);
	NewFormation.M_RandomPatrolWithAttackMoveState.M_Settings.GuardTimePerPatrolPointIteration = FMath::Max(
		GuardTimePerPatrolPointIteration,
		0.f);
	NewFormation.M_RandomPatrolWithAttackMoveState.M_Settings.GuardSphereRadius = FMath::Max(GuardSphereRadius, 50.f);

	const int32 FirstPatrolPointIndex = GetInitialPatrolPointIndex(
		PatrolPoints,
		OverrideFirstPatrolPointIndex,
		FormationID);
	if (not PatrolPoints.IsValidIndex(FirstPatrolPointIndex))
	{
		RTSFunctionLibrary::ReportError("Failed to choose first patrol point for random patrol formation.");
		return;
	}
	NewFormation.M_RandomPatrolWithAttackMoveState.M_CurrentPatrolPointIndex = FirstPatrolPointIndex;
	const TArray<FVector> InitialWaypoints = {PatrolPoints[FirstPatrolPointIndex]};
	const FRotator InitialDirection = GetRandomPatrolDirectionForPoint(NewFormation, FirstPatrolPointIndex);
	InitWaypointsAndDirections(NewFormation, InitialDirection, InitialWaypoints);

	TMap<TWeakInterfacePtr<ICommands>, float> MapGuidToFormationRadius;
	for (auto EachSquad : SquadControllers)
	{
		if (not IsValid(EachSquad))
		{
			continue;
		}
		MapGuidToFormationRadius.Add(EachSquad, ExtractFormationRadiusForUnit(EachSquad));
	}
	for (auto EachTank : TankMasters)
	{
		if (not IsValid(EachTank))
		{
			continue;
		}
		MapGuidToFormationRadius.Add(EachTank, ExtractFormationRadiusForUnit(EachTank));
	}

	InitFormationOffsets(NewFormation, MapGuidToFormationRadius, MaxFormationWidth, FormationOffsetMlt);
	SaveNewFormation(NewFormation);
	StartFormationMovement(NewFormation);
}

void UEnemyFormationController::DebugAllActiveFormations() const
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		for (auto FormationTuple : M_ActiveFormations)
		{
			DebugDrawFormation(FormationTuple.Value);
		}
	}
}

void UEnemyFormationController::GetActiveFormationData(TArray<FFormationData>& OutFormationData) const
{
	OutFormationData.Reserve(OutFormationData.Num() + M_ActiveFormations.Num());
	for (const auto& FormationPair : M_ActiveFormations)
	{
		OutFormationData.Add(FormationPair.Value);
	}
}

void UEnemyFormationController::GetAttackAndPatrolUnits(TArray<AActor*>& OutUnits) const
{
	for (const auto& FormationPair : M_ActiveFormations)
	{
		const FFormationData& Formation = FormationPair.Value;
		if (not Formation.bIsAttackMoveFormation && not Formation.bIsRandomPatrolWithAttackMoveFormation)
		{
			continue;
		}
		for (const FFormationUnitData& Member : Formation.FormationUnits)
		{
			AActor* const Unit = Member.Unit.IsValid() ? Member.Unit->GetOwnerActor() : nullptr;
			if (IsValid(Unit))
			{
				OutUnits.AddUnique(Unit);
			}
		}
	}
}

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
TArray<FEnemyAIShippingFormationProgress>
UEnemyFormationController::ShippingTest_GetFormationProgressHistory() const
{
	TArray<FEnemyAIShippingFormationProgress> ProgressHistory;
	M_ShippingTest_FormationProgressByID.GenerateValueArray(ProgressHistory);
	ProgressHistory.Sort([](
		const FEnemyAIShippingFormationProgress& Left,
		const FEnemyAIShippingFormationProgress& Right)
	{
		return Left.FormationID < Right.FormationID;
	});
	return ProgressHistory;
}

TArray<int32> UEnemyFormationController::ShippingTest_GetActiveFormationIDs() const
{
	TArray<int32> FormationIDs;
	M_ActiveFormations.GenerateKeyArray(FormationIDs);
	FormationIDs.Sort();
	return FormationIDs;
}

bool UEnemyFormationController::ShippingTest_GetFormationProgressByID(
	const int32 FormationID,
	FEnemyAIShippingFormationProgress& OutProgress) const
{
	const FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(FormationID);
	if (not Progress)
	{
		return false;
	}

	OutProgress = *Progress;
	return true;
}

void UEnemyFormationController::ShippingTest_RecordFormationCreated(const FFormationData& Formation) const
{
	ShippingTest_PruneFormationProgressHistory();

	FEnemyAIShippingFormationProgress Progress;
	Progress.FormationID = Formation.FormationID;
	Progress.bIsActive = true;
	Progress.InitialWaypointCount = Formation.FormationWaypoints.Num();
	Progress.PatrolPointCount = Formation.M_RandomPatrolWithAttackMoveState.M_PatrolPoints.Num();
	Progress.CurrentWaypointIndex = Formation.CurrentWaypointIndex;
	Progress.CurrentPatrolPointIndex =
		Formation.M_RandomPatrolWithAttackMoveState.M_CurrentPatrolPointIndex;
	if (Formation.bIsRandomPatrolWithAttackMoveFormation)
	{
		Progress.FormationKind = EEnemyAIShippingFormationKind::RandomPatrolWithAttackMove;
	}
	else if (Formation.bIsAttackMoveFormation)
	{
		Progress.FormationKind = EEnemyAIShippingFormationKind::AttackMove;
	}
	else
	{
		Progress.FormationKind = EEnemyAIShippingFormationKind::Move;
	}

	for (const FFormationUnitData& FormationUnit : Formation.FormationUnits)
	{
		if (not FormationUnit.IsValidFormationUnit())
		{
			continue;
		}

		if (FormationUnit.Unit->GetIsSquadUnit())
		{
			Progress.InitialSquadCount++;
			continue;
		}
		Progress.InitialTankCount++;
	}

	Progress.InitialUnitCount = Progress.InitialSquadCount + Progress.InitialTankCount;
	Progress.CurrentUnitCount = Progress.InitialUnitCount;
	if (not Formation.FormationWaypoints.IsEmpty())
	{
		Progress.FirstDestination = Formation.FormationWaypoints[0];
		Progress.FinalDestination = Formation.FormationWaypoints.Last();
	}

	M_ShippingTest_FormationProgressByID.Add(Formation.FormationID, Progress);
}

void UEnemyFormationController::ShippingTest_UpdateFormationState(const FFormationData& Formation) const
{
	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(Formation.FormationID);
	if (not Progress)
	{
		return;
	}

	Progress->CurrentUnitCount = Formation.FormationUnits.Num();
	Progress->CurrentWaypointIndex = Formation.CurrentWaypointIndex;
	Progress->CurrentPatrolPointIndex =
		Formation.M_RandomPatrolWithAttackMoveState.M_CurrentPatrolPointIndex;
}

void UEnemyFormationController::ShippingTest_MarkFormationInactive(
	const int32 FormationID,
	const EEnemyAIShippingFormationEndReason EndReason) const
{
	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(FormationID);
	if (not Progress)
	{
		return;
	}

	Progress->bIsActive = false;
	Progress->EndReason = EndReason;
}

void UEnemyFormationController::ShippingTest_RecordUnitWaypointArrival(const int32 FormationID) const
{
	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(FormationID);
	if (not Progress)
	{
		return;
	}

	Progress->UnitWaypointArrivalCount++;
}

void UEnemyFormationController::ShippingTest_RecordFormationWaypointAdvance(
	const FFormationData& Formation) const
{
	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(Formation.FormationID);
	if (not Progress)
	{
		return;
	}

	Progress->FormationWaypointAdvanceCount++;
	ShippingTest_UpdateFormationState(Formation);
}

void UEnemyFormationController::ShippingTest_RecordFinalDestination(const FFormationData& Formation) const
{
	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(Formation.FormationID);
	if (not Progress)
	{
		return;
	}

	Progress->FinalDestinationReachedCount++;
	Progress->bReachedFinalDestination = true;
	ShippingTest_UpdateFormationState(Formation);
}

void UEnemyFormationController::ShippingTest_RecordPatrolPointArrival(const FFormationData& Formation) const
{
	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(Formation.FormationID);
	if (not Progress)
	{
		return;
	}

	Progress->PatrolPointArrivalCount++;
	ShippingTest_UpdateFormationState(Formation);
}

void UEnemyFormationController::ShippingTest_RecordPatrolGuardIteration(const FFormationData& Formation) const
{
	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(Formation.FormationID);
	if (not Progress)
	{
		return;
	}

	Progress->PatrolGuardIterationCount++;
}

void UEnemyFormationController::ShippingTest_RecordPatrolPointAdvance(const FFormationData& Formation) const
{
	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(Formation.FormationID);
	if (not Progress)
	{
		return;
	}

	Progress->PatrolPointAdvanceCount++;
	ShippingTest_UpdateFormationState(Formation);
}

void UEnemyFormationController::ShippingTest_RecordCombatDecision(
	const FFormationData& Formation,
	const bool bHasCombatUnits,
	const bool bCanAdvance) const
{
	if (not bHasCombatUnits)
	{
		return;
	}

	FEnemyAIShippingFormationProgress* Progress = M_ShippingTest_FormationProgressByID.Find(Formation.FormationID);
	if (not Progress)
	{
		return;
	}

	if (bCanAdvance)
	{
		Progress->CombatTimeoutAdvanceCount++;
		return;
	}
	Progress->CombatHoldCount++;
}

void UEnemyFormationController::ShippingTest_RecordMovementErrorForUnit(
	const TWeakInterfacePtr<ICommands>& Unit) const
{
	for (const TPair<int32, FFormationData>& FormationPair : M_ActiveFormations)
	{
		for (const FFormationUnitData& FormationUnit : FormationPair.Value.FormationUnits)
		{
			if (FormationUnit.Unit != Unit)
			{
				continue;
			}

			FEnemyAIShippingFormationProgress* Progress =
				M_ShippingTest_FormationProgressByID.Find(FormationPair.Key);
			if (not Progress)
			{
				return;
			}

			Progress->MovementErrorCount++;
			return;
		}
	}
}

void UEnemyFormationController::ShippingTest_PruneFormationProgressHistory() const
{
	if (M_ShippingTest_FormationProgressByID.Num() <
		EnemyFormationConstants::ShippingTestMaxFormationProgressHistory)
	{
		return;
	}

	int32 OldestInactiveFormationID = MAX_int32;
	int32 OldestFormationID = MAX_int32;
	for (const TPair<int32, FEnemyAIShippingFormationProgress>& ProgressPair :
		M_ShippingTest_FormationProgressByID)
	{
		OldestFormationID = FMath::Min(OldestFormationID, ProgressPair.Key);
		if (not ProgressPair.Value.bIsActive)
		{
			OldestInactiveFormationID = FMath::Min(OldestInactiveFormationID, ProgressPair.Key);
		}
	}

	const int32 FormationIDToRemove = OldestInactiveFormationID != MAX_int32
		? OldestInactiveFormationID
		: OldestFormationID;
	if (FormationIDToRemove != MAX_int32)
	{
		M_ShippingTest_FormationProgressByID.Remove(FormationIDToRemove);
	}
}
#endif

void UEnemyFormationController::RemoveActiveFormationsByID(const TArray<int32>& FormationIDs)
{
	for (const int32 FormationID : FormationIDs)
	{
		FFormationData* ActiveFormation = M_ActiveFormations.Find(FormationID);
		if (not ActiveFormation)
		{
			continue;
		}

		for (FFormationUnitData& FormationUnit : ActiveFormation->FormationUnits)
		{
			if (not FormationUnit.IsValidFormationUnit())
			{
				continue;
			}

			if (not FormationUnit.MovementCompleteHandle.IsValid())
			{
				continue;
			}

			FormationUnit.Unit->OnUnitIdleAndNoNewCommandsDelegate.Remove(FormationUnit.MovementCompleteHandle);
		}

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
		ShippingTest_MarkFormationInactive(
			FormationID,
			EEnemyAIShippingFormationEndReason::ExplicitRemoval);
#endif
		M_ActiveFormations.Remove(FormationID);
	}

	if (M_ActiveFormations.Num() > 0)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_FormationCheckTimerHandle);
	}
}


TArray<AActor*> UEnemyFormationController::RemoveUnitsFromAnyFormation(
	const TArray<ASquadController*>& SquadControllers,
	const TArray<ATankMaster*>& TankMasters)
{
	if (SquadControllers.IsEmpty() && TankMasters.IsEmpty())
	{
		return {};
	}
	TArray<AActor*> ActorsRemoved;

	TSet<TWeakObjectPtr<AActor>> UnitsToRemove;
	for (ASquadController* SquadController : SquadControllers)
	{
		if (IsValid(SquadController))
		{
			UnitsToRemove.Add(SquadController);
		}
	}
	for (ATankMaster* TankMaster : TankMasters)
	{
		if (IsValid(TankMaster))
		{
			UnitsToRemove.Add(TankMaster);
		}
	}

	if (UnitsToRemove.IsEmpty())
	{
		return {};
	}

	TArray<int32> FormationsToRemove;
	for (TPair<int32, FFormationData>& FormationPair : M_ActiveFormations)
	{
		FFormationData& FormationData = FormationPair.Value;
		for (int32 UnitIndex = FormationData.FormationUnits.Num() - 1; UnitIndex >= 0; --UnitIndex)
		{
			FFormationUnitData& FormationUnitData = FormationData.FormationUnits[UnitIndex];
			AActor* FormationActor = Cast<AActor>(FormationUnitData.Unit.GetObject());
			if (not IsValid(FormationActor))
			{
				continue;
			}

			if (not UnitsToRemove.Contains(FormationActor))
			{
				continue;
			}

			// A callback left behind reports a missing formation each time the unit goes idle, for the rest of the match.
			UnbindFormationUnitMovementCallback(FormationUnitData);
			ActorsRemoved.Add(FormationActor);
			FormationData.FormationUnits.RemoveAtSwap(UnitIndex);
		}

		if (FormationData.FormationUnits.IsEmpty())
		{
			FormationsToRemove.Add(FormationPair.Key);
		}

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
		ShippingTest_UpdateFormationState(FormationData);
#endif
	}

	for (const int32 FormationID : FormationsToRemove)
	{
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
		ShippingTest_MarkFormationInactive(
			FormationID,
			EEnemyAIShippingFormationEndReason::UnitsRemoved);
#endif
		M_ActiveFormations.Remove(FormationID);
	}
	return ActorsRemoved;
}

void UEnemyFormationController::BeginPlay()
{
	Super::BeginPlay();

	// Re-bind the owning controller at runtime; constructor-time InitFormationController(this) captures the
	// class default object for a placed controller.
	M_EnemyController = Cast<AEnemyController>(GetOwner());

	CacheGenerationSeedFromGameInstance();
}

void UEnemyFormationController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_FormationCheckTimerHandle);
	}
}

bool UEnemyFormationController::EnsureEnemyControllerIsValid()
{
	// Always re-bind to the actual owner so a stale reference (e.g. the class default object captured at
	// construction) can never be used; fall back to the cached value only if the owner is momentarily
	// unavailable (e.g. during teardown).
	if (AEnemyController* OwningController = Cast<AEnemyController>(GetOwner()))
	{
		M_EnemyController = OwningController;
		return true;
	}
	if (M_EnemyController.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_EnemyController"),
		TEXT("UEnemyFormationController::EnsureEnemyControllerIsValid"),
		this);
	return false;
}

void UEnemyFormationController::CacheGenerationSeedFromGameInstance()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	UGameInstance* const GameInstance = World->GetGameInstance();
	URTSGameInstance* const RTSGameInstance = Cast<URTSGameInstance>(GameInstance);
	if (not IsValid(RTSGameInstance))
	{
		RTSFunctionLibrary::ReportError("Enemy formation controller could not cache generation seed from game instance.");
		return;
	}

	const FCampaignGenerationSettings CampaignGenerationSettings = RTSGameInstance->GetCampaignGenerationSettings();
	M_CachedGenerationSeed = CampaignGenerationSettings.GenerationSeed;
}

int32 UEnemyFormationController::GetSeededIndex(const int32 OptionCount, const int32 DecisionSalt) const
{
	if (OptionCount <= 0)
	{
		return INDEX_NONE;
	}

	const uint32 CombinedSeed = static_cast<uint32>(M_CachedGenerationSeed)
		+ static_cast<uint32>(DecisionSalt)
		+ static_cast<uint32>(M_SeedDecisionCounter);
	FRandomStream SeededRandomStream(static_cast<int32>(CombinedSeed));
	++M_SeedDecisionCounter;
	return SeededRandomStream.RandRange(0, OptionCount - 1);
}

float UEnemyFormationController::GetSeededFloatInRange(
	const float MinValue,
	const float MaxValue,
	const int32 DecisionSalt) const
{
	const uint32 CombinedSeed = static_cast<uint32>(M_CachedGenerationSeed)
		+ static_cast<uint32>(DecisionSalt)
		+ static_cast<uint32>(M_SeedDecisionCounter);
	FRandomStream SeededRandomStream(static_cast<int32>(CombinedSeed));
	++M_SeedDecisionCounter;
	return SeededRandomStream.FRandRange(MinValue, MaxValue);
}

void UEnemyFormationController::CheckFormations()
{
	// First, prune dead units and drop empty formations:
	CleanupInvalidFormations();

	// Early-out if nothing left
	if (M_ActiveFormations.Num() == 0)
	{
		GetWorld()->GetTimerManager().ClearTimer(M_FormationCheckTimerHandle);
		return;
	}

	// Then  idle→teleport→reorder logic on the survivors:
	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(GetWorld());
	// May delete formations in this loop; so snapshot keys first and re-fetch live data each iteration.
	TArray<int32> FormationIDs;
	M_ActiveFormations.GenerateKeyArray(FormationIDs);
	if (M_StartingWave.IsSet())
	{
		FormationIDs.RemoveSingle(M_StartingWave.GetValue());
	}
	for (const int32 FormationID : FormationIDs)
	{
		FFormationData* Formation = M_ActiveFormations.Find(FormationID);
		if (not Formation)
		{
			continue;
		}

		if (not Formation->FormationWaypoints.IsValidIndex(Formation->CurrentWaypointIndex) ||
			not Formation->FormationWaypointDirections.IsValidIndex(Formation->CurrentWaypointIndex))
		{
			RTSFunctionLibrary::ReportError(
				TEXT("On formation check formation has no valid waypoint index but it is still active!"));
			continue;
		}

		const FVector& WayLoc = Formation->FormationWaypoints[Formation->CurrentWaypointIndex];
		const FRotator& WayDir = Formation->FormationWaypointDirections[Formation->CurrentWaypointIndex];

		UpdateFormationUnitMovementProgress(*Formation, WayLoc, WayDir, NavSys);

		if (Formation->M_AlarmConvergeState.bM_IsConverging)
		{
			HandleAlarmConvergeFormation(*Formation);
			continue;
		}

		if (Formation->bIsRandomPatrolWithAttackMoveFormation)
		{
			HandleRandomPatrolWithAttackMoveFormation(*Formation);
			continue;
		}

		if (Formation->bIsAttackMoveFormation)
		{
			HandleAttackMoveFormation(*Formation, WayLoc, WayDir);
			continue;
		}

		HandleFormationIdleUnits(*Formation, WayLoc, WayDir);
	}
	StartPendingStragglerGroups();
}

void UEnemyFormationController::UpdateFormationUnitMovementProgress(
	FFormationData& Formation,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection,
	UNavigationSystemV1* NavSys)
{
	for (FFormationUnitData& UnitData : Formation.FormationUnits)
	{
		if (not UnitData.IsValidFormationUnit())
		{
			continue;
		}

		if (UnitData.bHasReachedNextDestination)
		{
			continue;
		}

		UpdateFormationUnitStuckState(UnitData, WaypointLocation, WaypointDirection, NavSys);
	}
}

void UEnemyFormationController::UpdateFormationUnitStuckState(
	FFormationUnitData& FormationUnit,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection,
	UNavigationSystemV1* NavSys)
{
	if (not FormationUnit.IsValidFormationUnit())
	{
		return;
	}

	const FVector UnitLocation = FormationUnit.Unit->GetOwnerLocation();
	if (not FormationUnit.bM_HasLastKnownLocation)
	{
		FormationUnit.M_LastKnownLocation = UnitLocation;
		FormationUnit.bM_HasLastKnownLocation = true;
		return;
	}

	const float DistanceMovedSquared = FVector::DistSquared(UnitLocation, FormationUnit.M_LastKnownLocation);
	FormationUnit.M_LastKnownLocation = UnitLocation;

	// An attack-move engagement stands still between shots without always counting as combat; it is not stuck.
	if (GetIsFormationUnitInCombat(FormationUnit)
		or FormationUnit.Unit->GetActiveCommandID() == EAbilityID::IdAttack)
	{
		DebugFormationUnitStillMoving(FormationUnit, WaypointLocation, WaypointDirection, DistanceMovedSquared);
		return;
	}

	if (GetHasUnitMovedEnough(DistanceMovedSquared))
	{
		DebugFormationUnitStillMoving(FormationUnit, WaypointLocation, WaypointDirection, DistanceMovedSquared);
		return;
	}
	// A vehicle that queues behind others stands still on purpose; teleporting it would put it inside their hulls.
	if (EnemyFormationVehicles::GetIsWaitingForVehicles(FormationUnit.Unit->GetOwnerActor()))
	{
		return;
	}

	FormationUnit.StuckCounts++;
	if (FormationUnit.StuckCounts <= EnemyFormationConstants::HowOftenTickStuckUnitTillTeleport)
	{
		DebugFormationUnitStillMoving(FormationUnit, WaypointLocation, WaypointDirection, DistanceMovedSquared);
		return;
	}
	if(FormationUnit.Unit->GetIsSquadUnit())
	{
		AttemptUnStuckSquad(FormationUnit);
		return;
	}
	// Unstuck vehicles.
	AttemptUnstuckWithTeleport(FormationUnit, WaypointLocation, WaypointDirection, NavSys);

}

FVector UEnemyFormationController::GetFormationUnitRawWaypointLocation(
	const FFormationUnitData& FormationUnit,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection) const
{
	return WaypointLocation + WaypointDirection.RotateVector(FormationUnit.Offset);
}

bool UEnemyFormationController::GetHasUnitMovedEnough(
	const float DistanceMovedSquared) const
{
	return DistanceMovedSquared >= EnemyFormationConstants::SquarredDistanceDeltaConsiderStuck;
}

bool UEnemyFormationController::TryTeleportStuckFormationUnit(
	FFormationUnitData& FormationUnit,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection,
	UNavigationSystemV1* NavSys) const
{
	if (not FormationUnit.IsValidFormationUnit())
	{
		return false;
	}

	if (not NavSys)
	{
		return false;
	}

	AActor* UnitActor = FormationUnit.Unit->GetOwnerActor();
	if (not IsValid(UnitActor))
	{
		return false;
	}
	FormationUnit.Unit->SetUnitToIdle();

	const FVector UnitLocation = UnitActor->GetActorLocation();
	const FVector RawWaypointLocation = GetFormationUnitRawWaypointLocation(
		FormationUnit,
		WaypointLocation,
		WaypointDirection);

	float ProjectionExtent = EnemyFormationConstants::FindTeleportLocationProjectionExtent;
	float TpDistance = EnemyFormationConstants::TeleportXYRange;
	float TpSideDistance = EnemyFormationConstants::TeleportSideRange;
	if (FormationUnit.bPreviousStuckTeleportsFailed)
	{
		TpDistance *= 1.33f * FormationUnit.StuckCounts;
		ProjectionExtent *= 3.f;
		TpSideDistance *= 1.33f * FormationUnit.StuckCounts;
	}
	for (int32 AttemptIndex = 0; AttemptIndex < EnemyFormationConstants::TeleportProjectionAttempts; ++AttemptIndex)
	{
		const float TeleportAngleDegrees = FMath::FRandRange(
			-EnemyFormationConstants::TeleportDegreesRange,
			EnemyFormationConstants::TeleportDegreesRange);
		FVector RawTeleportLocation = FVector::ZeroVector;
		if (AttemptIndex % 2 == 0)
		{
			RawTeleportLocation = GetTpLocationTowardsWayPoint(
				UnitLocation,
				RawWaypointLocation,
				TeleportAngleDegrees,
				TpDistance);
		}
		else
		{
			const FRotator UnitRotation = UnitActor->GetActorRotation();
			RawTeleportLocation = GetTpLocationToSide(
				AttemptIndex % 3 == 0,
				UnitLocation,
				TpSideDistance, AttemptIndex, UnitRotation
			);
		}

		bool bProjectionSuccess = false;
		const FVector ProjectedTeleportLocation = RTSFunctionLibrary::GetLocationProjected_WithNavSystem(
			NavSys,
			RawTeleportLocation,
			true,
			bProjectionSuccess,
			ProjectionExtent);

		if (not bProjectionSuccess)
		{
			if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
			{
				DebugTeleportAttempt(FColor::Red, RawTeleportLocation);
			}
			continue;
		}

		if (not EnemyFormationVehicles::GetIsClearOfVehicles(UnitActor, ProjectedTeleportLocation))
		{
			continue;
		}

		if (not UnitActor->TeleportTo(ProjectedTeleportLocation, UnitActor->GetActorRotation(), false, false))
		{
			if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
			{
				DebugTeleportAttempt(FColor::Black, RawTeleportLocation);
			}
			continue;
		}
		if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
		{
			DebugTeleportAttempt(FColor::Green, RawTeleportLocation);
		}
		FormationUnit.M_LastKnownLocation = ProjectedTeleportLocation;
		FormationUnit.bM_HasLastKnownLocation = true;
		return true;
	}
	return false;
}

FVector UEnemyFormationController::GetTpLocationTowardsWayPoint(
	const FVector& UnitLocation,
	const FVector& WaypointLocation,
	const float TeleportAngleDegrees,
	const float TpDistance) const
{
	FVector DirectionToWaypoint = WaypointLocation - UnitLocation;
	DirectionToWaypoint.Z = 0.f;
	if (DirectionToWaypoint.IsNearlyZero())
	{
		DirectionToWaypoint = FVector::ForwardVector;
	}
	const FVector NormalizedDirection = DirectionToWaypoint.GetSafeNormal();
	const FVector RotatedDirection = FRotator(0.f, TeleportAngleDegrees, 0.f).RotateVector(NormalizedDirection);
	return UnitLocation + RotatedDirection * TpDistance;
}

FVector UEnemyFormationController::GetTpLocationToSide(const bool bLeftSide, const FVector& UnitLocation,
                                                       const float SideOffsetDistance, const int32 Index,
                                                       const FRotator& UnitRotation) const
{
	const float IndexMlt = 1.f + (Index / 6);
	FVector SideOffset = FVector::ZeroVector;
	if (bLeftSide)
	{
		SideOffset = UnitRotation.RotateVector(FVector(0.f, -1.f, 0.f));
	}
	else
	{
		SideOffset = UnitRotation.RotateVector(FVector(0.f, 1.f, 0.f));
	}
	return UnitLocation + SideOffset * SideOffsetDistance * IndexMlt;
}

void UEnemyFormationController::DebugFormationUnitStillMoving(
	const FFormationUnitData& FormationUnit,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection,
	const float DistanceMovedSquared) const
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		if (not FormationUnit.IsValidFormationUnit())
		{
			return;
		}

		if (FormationUnit.Unit->GetActiveCommandID() == EAbilityID::IdIdle)
		{
			return;
		}

		using DeveloperSettings::GamePlay::Navigation::EnemyFormationPositionProjectionExtent;

		const FVector UnitLocation = FormationUnit.Unit->GetOwnerLocation();
		const FVector RawWaypointLocation = GetFormationUnitRawWaypointLocation(
			FormationUnit,
			WaypointLocation,
			WaypointDirection);
		const FVector ProjectedWaypointLocation = ProjectLocationOnNavMesh(
			RawWaypointLocation,
			EnemyFormationPositionProjectionExtent,
			false);
		const float DistanceToWaypointSquared = FVector::DistSquared(UnitLocation, ProjectedWaypointLocation);

		const float DebugTextHeightOffset = 200.f;
		const float DebugTextDurationSeconds = 2.f;
		const FVector DebugTextLocation = UnitLocation + FVector(0.f, 0.f, DebugTextHeightOffset);
		const FString DebugMessage = FString::Printf(
			TEXT("still moving\n%d / %d\n dist: %.2f\n prev dist: %.2f"),
			FormationUnit.StuckCounts,
			EnemyFormationConstants::HowOftenTickStuckUnitTillTeleport,
			DistanceToWaypointSquared,
			DistanceMovedSquared);
		DebugStringAtLocation(DebugMessage, DebugTextLocation, FColor::Cyan, DebugTextDurationSeconds);
	}
}

void UEnemyFormationController::DebugFormationUnitJustTeleported(const FFormationUnitData& FormationUnit,
                                                                 const FVector& WaypointLocation)
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		if (not FormationUnit.IsValidFormationUnit())
		{
			return;
		}

		const FVector UnitLocation = FormationUnit.Unit->GetOwnerLocation();
		const float SquaredDistToRawWayPoint = FVector::DistSquared(
			UnitLocation,
			GetFormationUnitRawWaypointLocation(FormationUnit, WaypointLocation, FRotator::ZeroRotator));
		const FString DebugString = "Unit just teleported."
			"\n Distance to raw waypoint squared: " + FString::SanitizeFloat(SquaredDistToRawWayPoint);
		const float DebugTextHeightOffset = 250.f;
		const float DebugTextDurationSeconds = 2.f;
		const FVector DebugTextLocation = UnitLocation + FVector(0.f, 0.f, DebugTextHeightOffset);
		DebugStringAtLocation(DebugString, DebugTextLocation, FColor::Red, DebugTextDurationSeconds);
	}
}

void UEnemyFormationController::DebugFormationUnitJustTeleported_AndFailed(const FFormationUnitData& FormationUnit,
                                                                           const FVector& WaypointLocation)
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		if (not FormationUnit.IsValidFormationUnit())
		{
			return;
		}

		const FVector UnitLocation = FormationUnit.Unit->GetOwnerLocation();
		const float SquaredDistToRawWayPoint = FVector::DistSquared(
			UnitLocation,
			GetFormationUnitRawWaypointLocation(FormationUnit, WaypointLocation, FRotator::ZeroRotator));
		const FString DebugString = "Unit FAILED TO TELEPORT."
			"\n Distance to raw waypoint squared: " + FString::SanitizeFloat(SquaredDistToRawWayPoint);
		const float DebugTextHeightOffset = 250.f;
		const float DebugTextDurationSeconds = 2.f;
		const FVector DebugTextLocation = UnitLocation + FVector(0.f, 0.f, DebugTextHeightOffset);
		DebugStringAtLocation(DebugString, DebugTextLocation, FColor::Red, DebugTextDurationSeconds);
	}
}

void UEnemyFormationController::HandleFormationIdleUnits(
	FFormationData& Formation,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection)
{
	for (auto& UnitData : Formation.FormationUnits)
	{
		// Do not reorder move if still stuck.
		if (not UnitData.bPreviousStuckTeleportsFailed && GetIsFormationUnitIdle(UnitData))
		{
			OnFormationUnitIdleReorderMove(
				UnitData, WaypointLocation, WaypointDirection, Formation.FormationID);
		}
	}
}

bool UEnemyFormationController::TryPushPastIntermediateWaypoint(FFormationData& Formation)
{
	const UWorld* const World = GetWorld();
	if (not Formation.AttackMoveSettings.bPushThroughWaypoints || not IsValid(World)
		|| not Formation.FormationWaypoints.IsValidIndex(Formation.CurrentWaypointIndex + 1))
	{
		return false;
	}

	const float Now = World->GetTimeSeconds();
	if (Formation.M_LegStartSeconds < 0.f)
	{
		Formation.M_LegStartSeconds = Now;
	}
	constexpr float MaxBlockedLegSeconds = 90.f;
	const float WaitSeconds = Formation.AttackMoveSettings.MaxStragglerWaitSeconds;
	const bool bRegroupExpired = WaitSeconds > 0.f && Formation.M_WaypointWaitStartSeconds >= 0.f
		&& Now - Formation.M_WaypointWaitStartSeconds >= WaitSeconds;
	if (not bRegroupExpired && Now - Formation.M_LegStartSeconds < MaxBlockedLegSeconds)
	{
		return false;
	}

	// Retarget late units too. Their old idle callbacks must never complete the new leg.
	for (FFormationUnitData& Unit : Formation.FormationUnits)
	{
		UnbindFormationUnitMovementCallback(Unit);
		Unit.StuckCounts = 0;
		Unit.bPreviousStuckTeleportsFailed = false;
	}
	OnCompleteFormationReached(&Formation);
	return true;
}

void UEnemyFormationController::AcceptUnitsShufflingAtTheirSpot(FFormationData& Formation) const
{
	using namespace EnemyFormationConstants;
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float NowSeconds = World->GetTimeSeconds();
	for (FFormationUnitData& UnitData : Formation.FormationUnits)
	{
		const bool bIsAtSpot = UnitData.IsValidFormationUnit() && not UnitData.bHasReachedNextDestination
			&& UnitData.MovementCompleteHandle.IsValid() && not GetIsFormationUnitInCombat(UnitData)
			&& FVector::Dist2D(UnitData.Unit->GetOwnerLocation(), UnitData.M_WaypointDestination) <= AtSpotRangeCm;
		if (not bIsAtSpot)
		{
			UnitData.M_AtSpotSinceSeconds = -1.f;
			continue;
		}
		if (UnitData.M_AtSpotSinceSeconds < 0.f)
		{
			UnitData.M_AtSpotSinceSeconds = NowSeconds;
			continue;
		}
		if (NowSeconds - UnitData.M_AtSpotSinceSeconds < AtSpotSecondsUntilArrived)
		{
			continue;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_FORMATION_AT_SPOT formation %d: %s counts as arrived"),
		       Formation.FormationID, *UnitData.Unit->GetOwnerName());
		// Its late idle callback must not complete the next leg.
		UnbindFormationUnitMovementCallback(UnitData);
		UnitData.bHasReachedNextDestination = true;
		UnitData.M_AtSpotSinceSeconds = -1.f;
	}
}

void UEnemyFormationController::HandleAttackMoveFormation(
	FFormationData& Formation,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection)
{
	if (TryPushPastIntermediateWaypoint(Formation))
	{
		return;
	}
	HandleFormationIdleUnits(Formation, WaypointLocation, WaypointDirection);
	AcceptUnitsShufflingAtTheirSpot(Formation);

	if (not GetDoAllFormationUnitsReachedWaypoint(Formation))
	{
		LogAttackMoveFormationWaiting(Formation);
		if (Formation.AttackMoveSettings.bPushThroughWaypoints || not TryDropAttackMoveStragglers(Formation)
			|| not GetDoAllFormationUnitsReachedWaypoint(Formation))
		{
			return;
		}
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	const float CurrentTimeSeconds = World->GetTimeSeconds();
	bool bHasCombatUnits = false;
	TArray<const FFormationUnitData*> CombatUnits;
	const bool bCanAdvance = GetCanAttackMoveFormationAdvance(
		Formation,
		CurrentTimeSeconds,
		bHasCombatUnits,
		CombatUnits);

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordCombatDecision(Formation, bHasCombatUnits, bCanAdvance);
#endif

	if (bHasCombatUnits && not bCanAdvance)
	{
		IssueAttackMoveHelpOrders(Formation, CombatUnits);
	}

	if (bCanAdvance)
	{
		OnCompleteFormationReached(&Formation);
	}
}

void UEnemyFormationController::LogAttackMoveFormationWaiting(FFormationData& Formation) const
{
	using EnemyFormationWaitLogConstants::WaitSecondsBeforeWarning;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float CurrentTimeSeconds = World->GetTimeSeconds();
	if (Formation.M_NextWaypointWaitLogTimeSeconds < 0.f)
	{
		Formation.M_NextWaypointWaitLogTimeSeconds = CurrentTimeSeconds + WaitSecondsBeforeWarning;
		return;
	}
	if (CurrentTimeSeconds < Formation.M_NextWaypointWaitLogTimeSeconds)
	{
		return;
	}
	Formation.M_NextWaypointWaitLogTimeSeconds = CurrentTimeSeconds + WaitSecondsBeforeWarning;
	int32 ReachedCount = 0;
	FString WaitingOn;
	for (const FFormationUnitData& UnitData : Formation.FormationUnits)
	{
		if (UnitData.bHasReachedNextDestination)
		{
			++ReachedCount;
			continue;
		}
		if (not UnitData.IsValidFormationUnit())
		{
			WaitingOn += TEXT(" [invalid unit]");
			continue;
		}
		const float DistanceMeters = FVector::Dist2D(UnitData.Unit->GetOwnerLocation(),
		                                             UnitData.M_WaypointDestination) / 100.f;
		WaitingOn += FString::Printf(TEXT(" [%s cmd=%s combat=%d stuck=%d tpFailed=%d %.0fm]"),
		                             *UnitData.Unit->GetOwnerName(),
		                             *UEnum::GetValueAsString(UnitData.Unit->GetActiveCommandID()),
		                             GetIsFormationUnitInCombat(UnitData) ? 1 : 0, UnitData.StuckCounts,
		                             UnitData.bPreviousStuckTeleportsFailed ? 1 : 0, DistanceMeters);
	}
	UE_LOG(LogTemp, Warning, TEXT("RTS_FORMATION_WAIT formation %d at waypoint %d/%d: %d/%d units reached, waiting on%s"),
	       Formation.FormationID, Formation.CurrentWaypointIndex + 1, Formation.FormationWaypoints.Num(), ReachedCount,
	       Formation.FormationUnits.Num(), *WaitingOn);
}

void UEnemyFormationController::HandleRandomPatrolWithAttackMoveFormation(FFormationData& Formation)
{
	HandleFormationIdleUnits(
		Formation,
		Formation.FormationWaypoints[Formation.CurrentWaypointIndex],
		Formation.FormationWaypointDirections[Formation.CurrentWaypointIndex]);

	if (not GetDoAllFormationUnitsReachedWaypoint(Formation))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	const float CurrentTimeSeconds = World->GetTimeSeconds();
	bool bHasCombatUnits = false;
	TArray<const FFormationUnitData*> CombatUnits;
	const bool bCanAdvance = GetCanAttackMoveFormationAdvance(
		Formation,
		CurrentTimeSeconds,
		bHasCombatUnits,
		CombatUnits);

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordCombatDecision(Formation, bHasCombatUnits, bCanAdvance);
#endif

	if (not bCanAdvance)
	{
		if (bHasCombatUnits)
		{
			IssueAttackMoveHelpOrders(Formation, CombatUnits);
		}
		return;
	}

	FFormationData::FRandomPatrolWithAttackMoveState& PatrolState = Formation.M_RandomPatrolWithAttackMoveState;
	if (not PatrolState.bM_IsGuardingCurrentPatrolPoint)
	{
		PatrolState.bM_IsGuardingCurrentPatrolPoint = true;
		PatrolState.M_CurrentGuardIteration = 0;
		PatrolState.M_NextGuardIterationTimeSeconds = CurrentTimeSeconds;
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
		ShippingTest_RecordPatrolPointArrival(Formation);
#endif
	}

	if (GetCanRandomPatrolGuardIterationExecute(Formation, CurrentTimeSeconds))
	{
		ExecuteRandomPatrolGuardIteration(Formation);
		PatrolState.M_CurrentGuardIteration++;
		PatrolState.M_NextGuardIterationTimeSeconds = CurrentTimeSeconds +
			PatrolState.M_Settings.GuardTimePerPatrolPointIteration;
		return;
	}

	if (PatrolState.M_CurrentGuardIteration >= PatrolState.M_Settings.AmountIterationsAtPatrolPoint)
	{
		TryAdvanceRandomPatrolFormation(Formation);
	}
}

bool UEnemyFormationController::GetCanRandomPatrolGuardIterationExecute(
	const FFormationData& Formation,
	const float CurrentTimeSeconds) const
{
	const FFormationData::FRandomPatrolWithAttackMoveState& PatrolState = Formation.M_RandomPatrolWithAttackMoveState;
	if (PatrolState.M_CurrentGuardIteration >= PatrolState.M_Settings.AmountIterationsAtPatrolPoint)
	{
		return false;
	}
	return CurrentTimeSeconds >= PatrolState.M_NextGuardIterationTimeSeconds;
}

void UEnemyFormationController::ExecuteRandomPatrolGuardIteration(FFormationData& Formation)
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
	if (not NavSys)
	{
		return;
	}

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordPatrolGuardIteration(Formation);
#endif

	for (FFormationUnitData& FormationUnit : Formation.FormationUnits)
	{
		TryMoveFormationUnitToRandomGuardLocation(Formation, FormationUnit, NavSys);
	}
}

void UEnemyFormationController::TryMoveFormationUnitToRandomGuardLocation(
	FFormationData& Formation,
	FFormationUnitData& FormationUnit,
	UNavigationSystemV1* NavSys)
{
	if (not FormationUnit.IsValidFormationUnit())
	{
		return;
	}

	const FFormationData::FRandomPatrolWithAttackMoveState& PatrolState = Formation.M_RandomPatrolWithAttackMoveState;
	const int32 CurrentPatrolPointIndex = PatrolState.M_CurrentPatrolPointIndex;
	if (not PatrolState.M_PatrolPoints.IsValidIndex(CurrentPatrolPointIndex))
	{
		return;
	}

	const FVector PatrolCenter = PatrolState.M_PatrolPoints[CurrentPatrolPointIndex];
	for (int32 AttemptIndex = 0; AttemptIndex < EnemyFormationConstants::GuardProjectionAttempts; ++AttemptIndex)
	{
		const float RandomAngleRadians = FMath::DegreesToRadians(
			GetSeededFloatInRange(
				0.f,
				360.f,
				Formation.FormationID + PatrolState.M_CurrentGuardIteration + AttemptIndex + 3901));
		const float RandomDistance = GetSeededFloatInRange(
			0.f,
			PatrolState.M_Settings.GuardSphereRadius,
			Formation.FormationID + PatrolState.M_CurrentGuardIteration + AttemptIndex + 4701);
		const FVector GuardOffset(
			FMath::Cos(RandomAngleRadians) * RandomDistance,
			FMath::Sin(RandomAngleRadians) * RandomDistance,
			0.f);
		const FVector CandidateLocation = PatrolCenter + GuardOffset;

		bool bProjectionSuccess = false;
		const FVector ProjectedLocation = RTSFunctionLibrary::GetLocationProjected_WithNavSystem(
			NavSys,
			CandidateLocation,
			true,
			bProjectionSuccess,
			Formation.AttackMoveSettings.ProjectionScale);
		if (not bProjectionSuccess)
		{
			continue;
		}

		const FRotator GuardRotation = UKismetMathLibrary::FindLookAtRotation(
			FormationUnit.Unit->GetOwnerLocation(),
			ProjectedLocation);
		const ECommandQueueError Error = FormationUnit.Unit->MoveToLocation(ProjectedLocation, true, GuardRotation);
		if (Error != ECommandQueueError::NoError)
		{
			OnUnitMovementError(FormationUnit.Unit, Error);
		}
		return;
	}
}

void UEnemyFormationController::TryAdvanceRandomPatrolFormation(FFormationData& Formation)
{
	const int32 NextPatrolPointIndex = GetRandomNextPatrolPointIndex(Formation);
	if (not Formation.M_RandomPatrolWithAttackMoveState.M_PatrolPoints.IsValidIndex(NextPatrolPointIndex))
	{
		return;
	}
	MoveRandomPatrolFormationToPatrolPoint(Formation, NextPatrolPointIndex);
}

void UEnemyFormationController::MoveRandomPatrolFormationToPatrolPoint(
	FFormationData& Formation,
	const int32 PatrolPointIndex)
{
	FFormationData::FRandomPatrolWithAttackMoveState& PatrolState = Formation.M_RandomPatrolWithAttackMoveState;
	if (not PatrolState.M_PatrolPoints.IsValidIndex(PatrolPointIndex))
	{
		return;
	}

	PatrolState.M_CurrentPatrolPointIndex = PatrolPointIndex;
	PatrolState.bM_IsGuardingCurrentPatrolPoint = false;
	PatrolState.M_CurrentGuardIteration = 0;

	const FVector NextPatrolLocation = PatrolState.M_PatrolPoints[PatrolPointIndex];
	const FRotator NextPatrolDirection = GetRandomPatrolDirectionForPoint(Formation, PatrolPointIndex);
	Formation.FormationWaypoints = {NextPatrolLocation};
	Formation.FormationWaypointDirections = {NextPatrolDirection};
	Formation.CurrentWaypointIndex = 0;

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordPatrolPointAdvance(Formation);
#endif

	MoveAllFormationUnitsToWaypoint(Formation, NextPatrolLocation, NextPatrolDirection);
}

void UEnemyFormationController::MoveAllFormationUnitsToWaypoint(
	FFormationData& Formation,
	const FVector& WaypointLocation,
	const FRotator& WaypointDirection)
{
	// Index loop: a unit's order can run callbacks; re-check the bounds every step.
	for (int32 UnitIndex = 0; UnitIndex < Formation.FormationUnits.Num(); ++UnitIndex)
	{
		FFormationUnitData& EachUnit = Formation.FormationUnits[UnitIndex];
		if (not EachUnit.IsValidFormationUnit())
		{
			continue;
		}
		MoveUnitToWayPoint(EachUnit, WaypointLocation, WaypointDirection, Formation.FormationID);
	}
}

// ------------------------------------------------------------------
// Alarm convergence
// ------------------------------------------------------------------

int32 UEnemyFormationController::ConvergePatrolFormationsOnLocation(
	const TArray<AActor*>& Units,
	const FVector& ConvergeLocation,
	const float CombatSecondsBeforeReturn,
	const float CombatCheckDelaySeconds)
{
	TSet<const AActor*> UnitsToSend;
	for (const AActor* Unit : Units)
	{
		if (IsValid(Unit))
		{
			UnitsToSend.Add(Unit);
		}
	}
	if (UnitsToSend.IsEmpty())
	{
		return 0;
	}

	int32 UnitsSent = 0;
	// Snapshot the keys: ordering units may run callbacks that touch the formation map.
	TArray<int32> FormationIDs;
	M_ActiveFormations.GenerateKeyArray(FormationIDs);
	for (const int32 FormationID : FormationIDs)
	{
		FFormationData* Formation = M_ActiveFormations.Find(FormationID);
		if (not Formation || not Formation->bIsRandomPatrolWithAttackMoveFormation)
		{
			continue;
		}
		const int32 MatchingUnitCount = GetCountOfFormationUnitsIn(*Formation, UnitsToSend);
		if (MatchingUnitCount <= 0)
		{
			continue;
		}
		StartAlarmConvergeForFormation(*Formation, ConvergeLocation, CombatSecondsBeforeReturn,
		                               CombatCheckDelaySeconds);
		UnitsSent += MatchingUnitCount;
	}
	return UnitsSent;
}

int32 UEnemyFormationController::GetCountOfFormationUnitsIn(
	const FFormationData& Formation,
	const TSet<const AActor*>& Units) const
{
	int32 MatchingUnitCount = 0;
	for (const FFormationUnitData& FormationUnit : Formation.FormationUnits)
	{
		const AActor* FormationActor = Cast<AActor>(FormationUnit.Unit.GetObject());
		if (IsValid(FormationActor) && Units.Contains(FormationActor))
		{
			++MatchingUnitCount;
		}
	}
	return MatchingUnitCount;
}

void UEnemyFormationController::StartAlarmConvergeForFormation(
	FFormationData& Formation,
	const FVector& ConvergeLocation,
	const float CombatSecondsBeforeReturn,
	const float CombatCheckDelaySeconds)
{
	using namespace EnemyFormationAlarmConvergeConstants;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	FVector FormationLocation = ConvergeLocation;
	const bool bHasFormationLocation = GetFormationAverageLocation(Formation, FormationLocation);
	const float DistanceToConverge = bHasFormationLocation ? FVector::Dist2D(FormationLocation, ConvergeLocation) : 0.f;

	FFormationData::FAlarmConvergeState& ConvergeState = Formation.M_AlarmConvergeState;
	ConvergeState.M_ConvergeLocation = ConvergeLocation;
	ConvergeState.M_CombatSecondsBeforeReturn = FMath::Max(CombatSecondsBeforeReturn, 0.f);
	ConvergeState.M_CombatCheckDelaySeconds = FMath::Max(CombatCheckDelaySeconds, 0.f);
	ConvergeState.M_MaxSecondsWithoutCombat = ConvergeState.M_CombatCheckDelaySeconds + BaseMaxSecondsWithoutCombat
		+ DistanceToConverge / AssumedSlowUnitSpeedCmPerSecond;
	ConvergeState.M_StartTimeSeconds = World->GetTimeSeconds();
	ConvergeState.M_FirstCombatTimeSeconds = -1.f;
	ConvergeState.M_AllArrivedTimeSeconds = -1.f;
	// Set before ordering: MoveUnitToWayPoint then gives unit attack-move orders (GetShouldUseUnitAttackMove).
	ConvergeState.bM_IsConverging = true;

	// The patrol point is kept; guarding there starts over once the formation returns.
	Formation.M_RandomPatrolWithAttackMoveState.bM_IsGuardingCurrentPatrolPoint = false;
	Formation.M_RandomPatrolWithAttackMoveState.M_CurrentGuardIteration = 0;

	const FRotator ConvergeDirection(0.f, (ConvergeLocation - FormationLocation).Rotation().Yaw, 0.f);
	Formation.FormationWaypoints = {ConvergeLocation};
	Formation.FormationWaypointDirections = {ConvergeDirection};
	Formation.CurrentWaypointIndex = 0;
	for (FFormationUnitData& FormationUnit : Formation.FormationUnits)
	{
		UnbindFormationUnitMovementCallback(FormationUnit);
	}
	MoveAllFormationUnitsToWaypoint(Formation, ConvergeLocation, ConvergeDirection);
}

void UEnemyFormationController::HandleAlarmConvergeFormation(FFormationData& Formation)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	if (UpdateAlarmConvergeTimers(Formation, World->GetTimeSeconds()))
	{
		ReturnAlarmConvergeFormationToPatrol(Formation);
		return;
	}
	// No guard or help orders while converging: both are plain moves that would cancel the attack-move.
	HandleFormationIdleUnits(
		Formation,
		Formation.FormationWaypoints[Formation.CurrentWaypointIndex],
		Formation.FormationWaypointDirections[Formation.CurrentWaypointIndex]);
}

bool UEnemyFormationController::UpdateAlarmConvergeTimers(
	FFormationData& Formation,
	const float CurrentTimeSeconds) const
{
	using namespace EnemyFormationAlarmConvergeConstants;
	FFormationData::FAlarmConvergeState& ConvergeState = Formation.M_AlarmConvergeState;
	// Fights on the way to a far target do not count yet; neither does an early arrival.
	if (CurrentTimeSeconds - ConvergeState.M_StartTimeSeconds < ConvergeState.M_CombatCheckDelaySeconds)
	{
		return false;
	}
	// The unit combat flag lapses a few seconds after the last shot, so the first combat is latched once.
	if (ConvergeState.M_FirstCombatTimeSeconds < 0.f && GetIsAnyFormationUnitInCombat(Formation))
	{
		ConvergeState.M_FirstCombatTimeSeconds = CurrentTimeSeconds;
	}
	if (ConvergeState.M_FirstCombatTimeSeconds >= 0.f)
	{
		return CurrentTimeSeconds - ConvergeState.M_FirstCombatTimeSeconds >= ConvergeState.M_CombatSecondsBeforeReturn;
	}
	if (ConvergeState.M_AllArrivedTimeSeconds < 0.f && GetDoAllFormationUnitsReachedWaypoint(Formation))
	{
		ConvergeState.M_AllArrivedTimeSeconds = CurrentTimeSeconds;
	}
	if (ConvergeState.M_AllArrivedTimeSeconds >= 0.f)
	{
		return CurrentTimeSeconds - ConvergeState.M_AllArrivedTimeSeconds >= ArrivedWithoutCombatLingerSeconds;
	}
	// A unit that cannot reach the location must not keep the formation there forever.
	return CurrentTimeSeconds - ConvergeState.M_StartTimeSeconds >= ConvergeState.M_MaxSecondsWithoutCombat;
}

void UEnemyFormationController::ReturnAlarmConvergeFormationToPatrol(FFormationData& Formation)
{
	// Cleared first so the return orders are plain moves: the formation breaks off instead of fighting on.
	Formation.M_AlarmConvergeState.bM_IsConverging = false;
	for (FFormationUnitData& FormationUnit : Formation.FormationUnits)
	{
		UnbindFormationUnitMovementCallback(FormationUnit);
	}
	const int32 ClosestPatrolPointIndex = GetClosestPatrolPointIndex(Formation);
	if (not Formation.M_RandomPatrolWithAttackMoveState.M_PatrolPoints.IsValidIndex(ClosestPatrolPointIndex))
	{
		RTSFunctionLibrary::ReportError("Patrol formation " + FString::FromInt(Formation.FormationID) +
			" has no patrol point to return to after the alarm."
			"\n At UEnemyFormationController::ReturnAlarmConvergeFormationToPatrol");
		return;
	}
	MoveRandomPatrolFormationToPatrolPoint(Formation, ClosestPatrolPointIndex);
}

bool UEnemyFormationController::GetIsAnyFormationUnitInCombat(const FFormationData& Formation) const
{
	for (const FFormationUnitData& FormationUnit : Formation.FormationUnits)
	{
		if (GetIsFormationUnitInCombat(FormationUnit))
		{
			return true;
		}
	}
	return false;
}

int32 UEnemyFormationController::GetClosestPatrolPointIndex(const FFormationData& Formation) const
{
	const TArray<FVector>& PatrolPoints = Formation.M_RandomPatrolWithAttackMoveState.M_PatrolPoints;
	FVector FormationLocation = FVector::ZeroVector;
	if (not GetFormationAverageLocation(Formation, FormationLocation))
	{
		return Formation.M_RandomPatrolWithAttackMoveState.M_CurrentPatrolPointIndex;
	}
	int32 ClosestIndex = INDEX_NONE;
	float ClosestDistanceSquared = TNumericLimits<float>::Max();
	for (int32 PointIndex = 0; PointIndex < PatrolPoints.Num(); ++PointIndex)
	{
		const float DistanceSquared = FVector::DistSquared2D(FormationLocation, PatrolPoints[PointIndex]);
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			ClosestIndex = PointIndex;
		}
	}
	return ClosestIndex;
}

bool UEnemyFormationController::GetFormationAverageLocation(
	const FFormationData& Formation,
	FVector& OutAverageLocation) const
{
	FVector LocationSum = FVector::ZeroVector;
	int32 ValidUnitCount = 0;
	for (const FFormationUnitData& FormationUnit : Formation.FormationUnits)
	{
		if (not FormationUnit.IsValidFormationUnit())
		{
			continue;
		}
		LocationSum += FormationUnit.Unit->GetOwnerLocation();
		++ValidUnitCount;
	}
	if (ValidUnitCount <= 0)
	{
		return false;
	}
	OutAverageLocation = LocationSum / ValidUnitCount;
	return true;
}

void UEnemyFormationController::UnbindFormationUnitMovementCallback(FFormationUnitData& FormationUnit) const
{
	if (not FormationUnit.IsValidFormationUnit() || not FormationUnit.MovementCompleteHandle.IsValid())
	{
		return;
	}
	FormationUnit.Unit->OnUnitIdleAndNoNewCommandsDelegate.Remove(FormationUnit.MovementCompleteHandle);
	FormationUnit.MovementCompleteHandle.Reset();
}

int32 UEnemyFormationController::GetRandomNextPatrolPointIndex(const FFormationData& Formation) const
{
	const FFormationData::FRandomPatrolWithAttackMoveState& PatrolState = Formation.M_RandomPatrolWithAttackMoveState;
	const int32 PatrolPointCount = PatrolState.M_PatrolPoints.Num();
	if (PatrolPointCount <= 1)
	{
		return PatrolState.M_CurrentPatrolPointIndex;
	}

	const int32 CurrentIndex = PatrolState.M_CurrentPatrolPointIndex;
	const int32 RandomIndex = GetSeededIndex(PatrolPointCount - 1, Formation.FormationID + 5811);
	if (RandomIndex < CurrentIndex)
	{
		return RandomIndex;
	}
	return RandomIndex + 1;
}

FRotator UEnemyFormationController::GetRandomPatrolDirectionForPoint(
	const FFormationData& Formation,
	const int32 PatrolPointIndex) const
{
	const FFormationData::FRandomPatrolWithAttackMoveState& PatrolState = Formation.M_RandomPatrolWithAttackMoveState;
	const int32 NextPatrolPointIndex = GetRandomNextPatrolPointIndex(Formation);
	if (PatrolState.M_PatrolPoints.IsValidIndex(NextPatrolPointIndex)
		&& PatrolState.M_PatrolPoints.IsValidIndex(PatrolPointIndex)
		&& NextPatrolPointIndex != PatrolPointIndex)
	{
		return UKismetMathLibrary::FindLookAtRotation(
			PatrolState.M_PatrolPoints[PatrolPointIndex],
			PatrolState.M_PatrolPoints[NextPatrolPointIndex]);
	}
	return FRotator::ZeroRotator;
}

int32 UEnemyFormationController::GetInitialPatrolPointIndex(
	const TArray<FVector>& PatrolPoints,
	const int32 OverrideFirstPatrolPointIndex,
	const int32 FormationID) const
{
	if (PatrolPoints.IsValidIndex(OverrideFirstPatrolPointIndex))
	{
		return OverrideFirstPatrolPointIndex;
	}

	return GetSeededIndex(PatrolPoints.Num(), FormationID + 1811);
}

bool UEnemyFormationController::GetDoAllFormationUnitsReachedWaypoint(const FFormationData& Formation) const
{
	for (const FFormationUnitData& UnitData : Formation.FormationUnits)
	{
		if (not UnitData.bHasReachedNextDestination)
		{
			return false;
		}
	}
	return true;
}

bool UEnemyFormationController::GetIsFormationUnitInCombat(const FFormationUnitData& FormationUnit) const
{
	if (not FormationUnit.IsValidFormationUnit())
	{
		return false;
	}

	// Uses RTS comp on the interface implementor.
	return FormationUnit.Unit->GetIsUnitInCombat();
}

float UEnemyFormationController::GetFormationUnitInnerRadius(const FFormationUnitData& FormationUnit) const
{
	if (not FormationUnit.IsValidFormationUnit())
	{
		return 0.f;
	}

	const AActor* UnitActor = FormationUnit.Unit->GetOwnerActor();
	if (not IsValid(UnitActor))
	{
		return 0.f;
	}

	const URTSComponent* RTSComponent = UnitActor->FindComponentByClass<URTSComponent>();
	if (not IsValid(RTSComponent))
	{
		return 0.f;
	}

	return RTSComponent->GetFormationUnitInnerRadius();
}

const FFormationUnitData* UEnemyFormationController::FindClosestCombatUnit(
	const FFormationUnitData& UnitToAssist,
	const TArray<const FFormationUnitData*>& CombatUnits) const
{
	if (not UnitToAssist.IsValidFormationUnit())
	{
		return nullptr;
	}

	const FVector UnitLocation = UnitToAssist.Unit->GetOwnerLocation();
	const FFormationUnitData* ClosestUnit = nullptr;
	float ClosestDistanceSquared = TNumericLimits<float>::Max();

	for (const FFormationUnitData* CombatUnit : CombatUnits)
	{
		if (not CombatUnit || not CombatUnit->IsValidFormationUnit())
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared(UnitLocation, CombatUnit->Unit->GetOwnerLocation());
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			ClosestUnit = CombatUnit;
		}
	}

	return ClosestUnit;
}

void UEnemyFormationController::IssueAttackMoveHelpOrders(
	const FFormationData& Formation,
	const TArray<const FFormationUnitData*>& CombatUnits) const
{
	if (CombatUnits.IsEmpty())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
	if (not NavSys)
	{
		return;
	}

	const float DebugTextDurationSeconds = 2.f;

	for (const FFormationUnitData& UnitData : Formation.FormationUnits)
	{
		IssueAttackMoveHelpOrderForUnit(Formation, UnitData, CombatUnits, NavSys, DebugTextDurationSeconds);
	}
}

void UEnemyFormationController::IssueAttackMoveHelpOrderForUnit(
	const FFormationData& Formation,
	const FFormationUnitData& UnitData,
	const TArray<const FFormationUnitData*>& CombatUnits,
	UNavigationSystemV1* NavSys,
	const float DebugTextDuration) const
{
	if (not UnitData.IsValidFormationUnit())
	{
		return;
	}
	if (GetIsFormationUnitInCombat(UnitData))
	{
		return;
	}

	const FFormationUnitData* ClosestCombatUnit = FindClosestCombatUnit(UnitData, CombatUnits);
	if (not ClosestCombatUnit)
	{
		return;
	}

	const float UnitInnerRadius = GetFormationUnitInnerRadius(UnitData);
	if (UnitInnerRadius <= 0.f)
	{
		return;
	}

	const FVector CombatUnitLocation = ClosestCombatUnit->Unit->GetOwnerLocation();
	FVector ProjectedLocation = CombatUnitLocation;
	if (not TryGetAttackMoveHelpLocation(
		Formation.AttackMoveSettings,
		CombatUnitLocation,
		UnitInnerRadius,
		NavSys,
		ProjectedLocation))
	{
		return;
	}

	const FVector UnitLocation = UnitData.Unit->GetOwnerLocation();
	const FRotator MoveRotation = UKismetMathLibrary::FindLookAtRotation(UnitLocation, ProjectedLocation);
	const ECommandQueueError Error = UnitData.Unit->MoveToLocation(ProjectedLocation, true, MoveRotation);
	if (Error != ECommandQueueError::NoError)
	{
		OnUnitMovementError(UnitData.Unit, Error);
		return;
	}

	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		UWorld* World = GetWorld();
		if (not World)
		{
			return;
		}

		const FString UnitName = UnitData.Unit->GetOwnerName();
		const float DebugTextHeight = 120.f;
		const FVector DebugTextLocation = ProjectedLocation + FVector(0.f, 0.f, DebugTextHeight);
		DrawDebugString(World, DebugTextLocation, "Helping combat unit: " + UnitName, nullptr, FColor::Yellow,
		                DebugTextDuration, false);
	}
}

bool UEnemyFormationController::TryGetAttackMoveHelpLocation(
	const FAttackMoveWaveSettings& AttackMoveSettings,
	const FVector& CombatUnitLocation,
	const float UnitInnerRadius,
	UNavigationSystemV1* NavSys,
	FVector& OutProjectedLocation) const
{
	const int32 MaxTries = AttackMoveSettings.MaxTriesFindNavPointForHelpOffset;
	if (MaxTries <= 0 || not NavSys)
	{
		return false;
	}

	const float FullCircleDegrees = 360.f;
	const float DebugSphereRadius = 45.f;
	const float DebugSphereDurationSeconds = 2.f;
	const int32 DebugSphereSegments = 12;

	for (int32 TryIndex = 0; TryIndex < MaxTries; ++TryIndex)
	{
		const float RandomMlt = GetSeededFloatInRange(
			AttackMoveSettings.HelpOffsetRadiusMltMin,
			AttackMoveSettings.HelpOffsetRadiusMltMax,
			TryIndex + 131);
		const float Distance = UnitInnerRadius * RandomMlt;
		const float RandomAngleDegrees = GetSeededFloatInRange(0.f, FullCircleDegrees, TryIndex + 271);
		const float RandomAngleRadians = FMath::DegreesToRadians(RandomAngleDegrees);
		const FVector OffsetDirection(FMath::Cos(RandomAngleRadians), FMath::Sin(RandomAngleRadians), 0.f);
		const FVector CandidateLocation = CombatUnitLocation + OffsetDirection * Distance;

		bool bProjectionSuccess = false;
		const FVector Projected = RTSFunctionLibrary::GetLocationProjected_WithNavSystem(
			NavSys,
			CandidateLocation,
			true,
			bProjectionSuccess,
			AttackMoveSettings.ProjectionScale);

		if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
		{
			DebugAttackMoveHelpProjection(
				CandidateLocation,
				Projected,
				bProjectionSuccess,
				DebugSphereRadius,
				DebugSphereSegments,
				DebugSphereDurationSeconds);
		}

		if (bProjectionSuccess)
		{
			OutProjectedLocation = Projected;
			return true;
		}
	}

	return false;
}

void UEnemyFormationController::DebugAttackMoveHelpProjection(
	const FVector& CandidateLocation,
	const FVector& ProjectedLocation,
	const bool bProjectionSuccess,
	const float DebugSphereRadius,
	const int32 DebugSphereSegments,
	const float DebugSphereDurationSeconds) const
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		UWorld* World = GetWorld();
		if (not World)
		{
			return;
		}

		const FColor DebugColor = bProjectionSuccess ? FColor::Green : FColor::Red;
		const FVector SphereLocation = bProjectionSuccess ? ProjectedLocation : CandidateLocation;
		DrawDebugSphere(
			World,
			SphereLocation,
			DebugSphereRadius,
			DebugSphereSegments,
			DebugColor,
			false,
			DebugSphereDurationSeconds);
	}
}

bool UEnemyFormationController::GetCanAttackMoveFormationAdvance(
	FFormationData& Formation,
	const float CurrentTimeSeconds,
	bool& bOutHasCombatUnits,
	TArray<const FFormationUnitData*>& OutCombatUnits)
{
	bOutHasCombatUnits = false;
	OutCombatUnits.Reset();

	const float MaxCombatTime = Formation.AttackMoveSettings.MaxAttackTimeBeforeAdvancingToNextWayPoint;
	bool bCanAdvance = true;

	for (FFormationUnitData& UnitData : Formation.FormationUnits)
	{
		if (not UnitData.IsValidFormationUnit())
		{
			continue;
		}

		if (not GetIsFormationUnitInCombat(UnitData))
		{
			UnitData.M_CombatStartTimeSeconds = -1.f;
			continue;
		}

		bOutHasCombatUnits = true;
		OutCombatUnits.Add(&UnitData);

		if (MaxCombatTime <= 0.f)
		{
			bCanAdvance = false;
			continue;
		}

		if (UnitData.M_CombatStartTimeSeconds < 0.f)
		{
			UnitData.M_CombatStartTimeSeconds = CurrentTimeSeconds;
			bCanAdvance = false;
			continue;
		}

		const float TimeInCombat = CurrentTimeSeconds - UnitData.M_CombatStartTimeSeconds;
		if (TimeInCombat < MaxCombatTime)
		{
			bCanAdvance = false;
		}
	}

	return bCanAdvance;
}

void UEnemyFormationController::InitWaypointsAndDirections(FFormationData& OutFormationData,
                                                           const FRotator& FinalWaypointDirection,
                                                           const TArray<FVector>& Waypoints) const
{
	OutFormationData.FormationWaypoints = Waypoints;
	OutFormationData.CurrentWaypointIndex = 0;
	// For each point calculate the direction to the next point, for the final point use the special rotator.
	const int32 NumWaypoints = Waypoints.Num();
	for (int32 i = 0; i < NumWaypoints; ++i)
	{
		const FVector& CurrentWaypoint = Waypoints[i];
		if (i + 1 < NumWaypoints)
		{
			const FVector& NextWaypoint = Waypoints[i + 1];
			FRotator DirectionToNext = UKismetMathLibrary::FindLookAtRotation(CurrentWaypoint, NextWaypoint);
			// A climb ahead must not rotate rear ranks underground at the foot of the ramp.
			if (OutFormationData.AttackMoveSettings.bPushThroughWaypoints)
			{
				DirectionToNext.Pitch = 0.f;
			}
			OutFormationData.FormationWaypointDirections.Add(DirectionToNext);
			continue;
		}
		OutFormationData.FormationWaypointDirections.Add(FinalWaypointDirection);
	}
}

void UEnemyFormationController::SaveNewFormation(const FFormationData& NewFormation)
{
	if (not GetWorld())
	{
		return;
	}
	using EnemyAISettings::EnemyFormationCheckInterval;
	// store into the map _before_ any callbacks fire
	M_ActiveFormations.Add(NewFormation.FormationID, NewFormation);
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordFormationCreated(NewFormation);
#endif
	if (not M_FormationCheckTimerHandle.IsValid())
	{
		FTimerDelegate TimerDelegate;
		TWeakObjectPtr<UEnemyFormationController> WeakThis(this);
		TimerDelegate.BindLambda(
			[WeakThis]()-> void
			{
				if (WeakThis.IsValid())
				{
					WeakThis->CheckFormations();
				}
			});
		GetWorld()->GetTimerManager().SetTimer(M_FormationCheckTimerHandle, TimerDelegate, EnemyFormationCheckInterval,
		                                       true);
	}
}

void UEnemyFormationController::OnInvalidTankForFormation(const bool bHasReachedNext) const
{
	const FString ErrorMessage = bHasReachedNext
		                             ? TEXT("Tank has reached the next waypoint, but is invalid for the formation.")
		                             : TEXT("Tank is invalid for the formation and no waypoint reached.");
	RTSFunctionLibrary::ReportError("Invalid tank for formation with status: " + ErrorMessage);
}

void UEnemyFormationController::OnInvalidSquadForFormation(const bool bHasReachedNext) const
{
	const FString ErrorMessage = bHasReachedNext
		                             ? TEXT("Squad has reached the next waypoint, but is invalid for the formation.")
		                             : TEXT("Squad is invalid for the formation and no waypoint reached.");
	RTSFunctionLibrary::ReportError("Invalid Squad for formation with status: " + ErrorMessage);
}

FVector UEnemyFormationController::ProjectLocationOnNavMesh(const FVector& Location, const float Radius,
                                                            const bool bProjectInZDirection) const
{
	const float ProjectionRadius = Radius > 0 ? Radius : 200.f;
	const float ZDirectionRadius = bProjectInZDirection ? ProjectionRadius : 5.f;
	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(GetWorld());
	if (not NavSys)
	{
		return Location;
	}
	FNavLocation ProjectedLocation;
	const FVector ProjectionExtent(ProjectionRadius, ProjectionRadius, ZDirectionRadius);

	if (NavSys->ProjectPointToNavigation(Location, ProjectedLocation, ProjectionExtent))
	{
		// Successfully projected onto navmesh
		return ProjectedLocation.Location;
	}
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		Debug(TEXT("NavMesh projection failed in EnemyController."));
	}
	return Location;
}

float UEnemyFormationController::ExtractFormationRadiusForUnit(const TObjectPtr<AActor>& FormationUnit) const
{
	if (const URTSComponent* RTSComp = FormationUnit->FindComponentByClass<URTSComponent>())
	{
		return RTSComp->GetFormationUnitInnerRadius();
	}
	const FString UnitName = FormationUnit->GetName();
	RTSFunctionLibrary::ReportError("Could not get formation radius for unit: " + UnitName +
		"\n This is likely because the unit does not have a RTSComponent. "
		"\n See UEnemyFormationController::ExtractFormationRadiusForUnit"
		"\n falling back to 350 units");
	return 350.f;
}

bool UEnemyFormationController::EnsureFormationRequestIsValid(
	const TArray<ASquadController*>& SquadControllers, const TArray<ATankMaster*>& TankMasters,
	int32& OutMaxFormationWidth) const
{
	if (SquadControllers.IsEmpty() && TankMasters.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Formation request made with no units!"
			"\n see UEnemyFormationController ");
		return false;
	}
	if (OutMaxFormationWidth <= 0)
	{
		if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
		{
			Debug("Formation request made with invalid width; fallback to 2");
		}
		OutMaxFormationWidth = 2;
	}
	return true;
}

bool UEnemyFormationController::GetShouldUseUnitAttackMove(const int32 FormationID) const
{
	const FFormationData* Formation = M_ActiveFormations.Find(FormationID);
	if (Formation == nullptr)
	{
		return false;
	}
	// A patrol answering an alarm fights whatever it meets on the way, in every game mode.
	if (Formation->M_AlarmConvergeState.bM_IsConverging)
	{
		return true;
	}
	const bool bFinalAssault = Formation->AttackMoveSettings.bPushThroughWaypoints
		&& not Formation->bIsRandomPatrolWithAttackMoveFormation
		&& Formation->CurrentWaypointIndex == Formation->FormationWaypoints.Num() - 1;
	return Formation->bIsAttackMoveFormation && (bM_UseUnitAttackMoveOrders || bFinalAssault);
}

void UEnemyFormationController::MoveUnitToWayPoint(FFormationUnitData& FormationUnit, const FVector& WaypointLocation,
                                                   const FRotator& WaypointDirection, const int32 FormationID)
{
	using DeveloperSettings::GamePlay::Navigation::EnemyFormationPositionProjectionExtent;
	if (not FormationUnit.IsValidFormationUnit())
	{
		return;
	}
	// Calculate base location with waypoint location + offset in the direction of this waypoint.
	FVector LocationToProject = WaypointLocation + WaypointDirection.RotateVector(FormationUnit.Offset);

	const FFormationData* const Formation = M_ActiveFormations.Find(FormationID);
	const bool bProjectHeight = Formation && Formation->AttackMoveSettings.bPushThroughWaypoints;
	LocationToProject = ProjectLocationOnNavMesh(LocationToProject, EnemyFormationPositionProjectionExtent, bProjectHeight);
	FormationUnit.M_LastKnownLocation = FormationUnit.Unit->GetOwnerLocation();
	FormationUnit.bM_HasLastKnownLocation = true;
	FormationUnit.M_WaypointDestination = LocationToProject;
	// A running grenade or aim ability finishes first; the move then follows it in the queue.
	bool bResetOrderQueue = true;
	FEnemyOrderQueueHelpers::PrepareOrderBehindRunningAbility(FormationUnit.Unit.Get(), bResetOrderQueue);
	// Move the unit to the projected location; an attack move engages what it meets on the way and then resumes.
	const ECommandQueueError Error = GetShouldUseUnitAttackMove(FormationID)
		                                 ? FormationUnit.Unit->AttackMoveToLocation(
			                                 LocationToProject, bResetOrderQueue, WaypointDirection)
		                                 : FormationUnit.Unit->MoveToLocation(
			                                 LocationToProject, bResetOrderQueue, WaypointDirection);
	if (Error != ECommandQueueError::NoError)
	{
		OnUnitMovementError(FormationUnit.Unit, Error);
		return;
	}
	// A repeated order to the same waypoint replaces the callback, it must not add another one.
	UnbindFormationUnitMovementCallback(FormationUnit);
	TWeakObjectPtr<UEnemyFormationController> WeakThis(this);
	auto CallBackOnReached = [WeakThis, FormationID, UnitWeak = FormationUnit.Unit]()
	{
		if (WeakThis.IsValid() && UnitWeak.IsValid())
		{
			WeakThis->OnUnitReachedFWaypoint(UnitWeak, FormationID);
		}
	};

	// Save the handle to the delegate so we can unbind once the unit finished the movement.
	const FDelegateHandle Handle = FormationUnit.Unit->OnUnitIdleAndNoNewCommandsDelegate.AddLambda(CallBackOnReached);
	FormationUnit.MovementCompleteHandle = Handle;
	FormationUnit.bHasReachedNextDestination = false;
	FormationUnit.M_CombatStartTimeSeconds = -1.f;
}

void UEnemyFormationController::OnUnitMovementError(const TWeakInterfacePtr<ICommands> Unit,
                                                    const ECommandQueueError Error) const
{
	if (not Unit.IsValid())
	{
		return;
	}
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordMovementErrorForUnit(Unit);
#endif
	const FString BaseError = "Could not move unit for enemy formation.";
	const FString UnitName = Unit->GetOwnerName();
	switch (Error)
	{
	case ECommandQueueError::QueueFull:
		RTSFunctionLibrary::ReportError(BaseError + " Unit " + UnitName + " has full queue!");
		break;
	case ECommandQueueError::QueueInactive:
		RTSFunctionLibrary::ReportError(BaseError + " Unit " + UnitName + " has Inactive queue!");
		break;
	case ECommandQueueError::QueueHasPatrol:
		RTSFunctionLibrary::ReportError(BaseError + " Unit " + UnitName + " has a patrol queue.");
		break;
	case ECommandQueueError::CommandDataInvalid:
		RTSFunctionLibrary::ReportError(BaseError + " Unit " + UnitName + " has invalid command data.");
		break;
	case ECommandQueueError::AbilityNotAllowed:
		RTSFunctionLibrary::ReportError(
			BaseError + " Unit " + UnitName + " does not allow this ability.");
		break;
	default:
		break;
	}
}

void UEnemyFormationController::OnUnitReachedFWaypoint(TWeakInterfacePtr<ICommands> Unit, const int32 FormationID)
{
	FFormationData* Formation;
	if (not GetFormationDataForIDChecked(FormationID, Formation))
	{
		return;
	}
	FFormationUnitData* UnitInFormation;
	if (not GetUnitInFormation(Unit, Formation, UnitInFormation))
	{
		return;
	}
	// Unbind the delegate for this unit.
	(void)Unit->OnUnitIdleAndNoNewCommandsDelegate.Remove(UnitInFormation->MovementCompleteHandle);
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordUnitWaypointArrival(FormationID);
#endif
#if !UE_BUILD_SHIPPING || RTS_WITH_MAP_TESTS
	OnFormationUnitReachedWaypointForTest.Broadcast(Unit->GetOwnerActor(), UnitInFormation->M_WaypointDestination,
	                                                FormationID);
#endif
	// Note: this also marks this formation unit as "bHasReachedNextDestination".
	const bool bAllUnitsReached = Formation->CheckIfFormationReachedCurrentWayPoint(Unit, this);
	if (Formation->bIsAttackMoveFormation)
	{
		const UWorld* const World = GetWorld();
		if (Formation->AttackMoveSettings.bPushThroughWaypoints && Formation->M_WaypointWaitStartSeconds < 0.f
			&& IsValid(World))
		{
			Formation->M_WaypointWaitStartSeconds = World->GetTimeSeconds();
		}
		return;
	}
	if (bAllUnitsReached)
	{
		// Everyone reached the waypoint, move to the next one.
		OnCompleteFormationReached(Formation);
	}
	// Not all units in formation have reached yet, waiting for them to complete movement.
}

bool UEnemyFormationController::GetIsUnitMovingToFormationWaypoint(const AActor* UnitActor) const
{
	if (not IsValid(UnitActor))
	{
		return false;
	}
	for (const TPair<int32, FFormationData>& FormationPair : M_ActiveFormations)
	{
		for (const FFormationUnitData& FormationUnit : FormationPair.Value.FormationUnits)
		{
			if (not FormationUnit.Unit.IsValid() || FormationUnit.Unit->GetOwnerActor() != UnitActor)
			{
				continue;
			}
			return FormationUnit.MovementCompleteHandle.IsValid() && not FormationUnit.bHasReachedNextDestination;
		}
	}
	return false;
}

bool UEnemyFormationController::GetIsUnitInActiveFormation(const AActor* UnitActor) const
{
	if (not IsValid(UnitActor))
	{
		return false;
	}
	for (const TPair<int32, FFormationData>& FormationPair : M_ActiveFormations)
	{
		for (const FFormationUnitData& FormationUnit : FormationPair.Value.FormationUnits)
		{
			if (FormationUnit.Unit.IsValid() && FormationUnit.Unit->GetOwnerActor() == UnitActor)
			{
				return true;
			}
		}
	}
	return false;
}

bool UEnemyFormationController::GetHasFormationMoreWaypoints(const AActor* UnitActor) const
{
	if (not IsValid(UnitActor))
	{
		return false;
	}
	for (const TPair<int32, FFormationData>& FormationPair : M_ActiveFormations)
	{
		const FFormationData& Formation = FormationPair.Value;
		const bool bIsMember = Formation.FormationUnits.ContainsByPredicate([UnitActor](const FFormationUnitData& Member)
		{
			return Member.Unit.IsValid() && Member.Unit->GetOwnerActor() == UnitActor;
		});
		if (bIsMember)
		{
			return Formation.FormationWaypoints.IsValidIndex(Formation.CurrentWaypointIndex + 1);
		}
	}
	return false;
}

bool UEnemyFormationController::GetFormationDataForIDChecked(
	int32 FormationID,
	FFormationData*& OutFormation)
{
	// Find returns nullptr if missing
	FFormationData* Found = M_ActiveFormations.Find(FormationID);
	if (Found)
	{
		OutFormation = Found;
		return true;
	}

	RTSFunctionLibrary::ReportError(
		TEXT("Could not find active formation with ID: ") +
		FString::FromInt(FormationID) +
		TEXT("\n see UEnemyFormationController::GetFormationDataForIDChecked"));
	return false;
}

bool UEnemyFormationController::GetUnitInFormation(
	const TWeakInterfacePtr<ICommands>& Unit,
	FFormationData* FormationData,
	FFormationUnitData*& OutFormationUnit) const
{
	for (FFormationUnitData& EachUnit : FormationData->FormationUnits)
	{
		if (EachUnit.Unit == Unit)
		{
			OutFormationUnit = &EachUnit;
			return true;
		}
	}

	const FString UnitName = Unit.IsValid() ? Unit->GetOwnerName() : TEXT("Invalid");
	RTSFunctionLibrary::ReportError(
		TEXT("Could not find unit in formation with ID: ") +
		FString::FromInt(FormationData->FormationID) +
		TEXT("\n see UEnemyFormationController::GetUnitInFormation") +
		TEXT("\n Unit name: ") + UnitName);
	return false;
}


bool UEnemyFormationController::TryDropAttackMoveStragglers(FFormationData& Formation)
{
	const float MaxWaitSeconds = Formation.AttackMoveSettings.MaxStragglerWaitSeconds;
	const UWorld* World = GetWorld();
	if (MaxWaitSeconds <= 0.f || not IsValid(World))
	{
		return false;
	}
	const float NowSeconds = World->GetTimeSeconds();
	int32 ReachedCount = 0;
	for (const FFormationUnitData& UnitData : Formation.FormationUnits)
	{
		ReachedCount += UnitData.bHasReachedNextDestination ? 1 : 0;
	}
	// The wait only counts once most of the group stands at the waypoint; the drive there is not waiting.
	const bool bMostArrived = ReachedCount * 2 >= Formation.FormationUnits.Num();
	if (not bMostArrived)
	{
		Formation.M_WaypointWaitStartSeconds = -1.f;
		return false;
	}
	if (Formation.M_WaypointWaitStartSeconds < 0.f)
	{
		Formation.M_WaypointWaitStartSeconds = NowSeconds;
		return false;
	}
	if (NowSeconds - Formation.M_WaypointWaitStartSeconds < MaxWaitSeconds)
	{
		return false;
	}
	TArray<AActor*> DroppedUnits;
	// Backwards: stragglers are removed while iterating.
	for (int32 Index = Formation.FormationUnits.Num() - 1; Index >= 0; --Index)
	{
		FFormationUnitData& UnitData = Formation.FormationUnits[Index];
		if (UnitData.bHasReachedNextDestination || GetIsFormationUnitInCombat(UnitData))
		{
			continue;
		}
		AActor* UnitActor = UnitData.IsValidFormationUnit() ? UnitData.Unit->GetOwnerActor() : nullptr;
		UnbindFormationUnitMovementCallback(UnitData);
		Formation.FormationUnits.RemoveAt(Index);
		if (IsValid(UnitActor))
		{
			DroppedUnits.Add(UnitActor);
		}
	}
	if (DroppedUnits.IsEmpty())
	{
		return false;
	}
	FString Names;
	for (const AActor* Unit : DroppedUnits)
	{
		Names += TEXT(" ") + Unit->GetName();
	}
	UE_LOG(LogTemp, Warning, TEXT("RTS_FORMATION_DROP formation %d at waypoint %d/%d went on without%s after %.0f s"),
	       Formation.FormationID, Formation.CurrentWaypointIndex + 1, Formation.FormationWaypoints.Num(), *Names,
	       NowSeconds - Formation.M_WaypointWaitStartSeconds);
	// The stragglers follow as their own group on the rest of the route (slow ones catch up, a stuck one only holds
	// itself). Started after CheckFormations' loop: adding a formation now would move the one being handled.
	FPendingStragglerGroup& Group = M_PendingStragglerGroups.AddDefaulted_GetRef();
	for (AActor* Unit : DroppedUnits)
	{
		Group.Units.Add(Unit);
	}
	for (int32 Index = Formation.CurrentWaypointIndex; Index < Formation.FormationWaypoints.Num(); ++Index)
	{
		Group.Waypoints.Add(Formation.FormationWaypoints[Index]);
	}
	Group.FinalWaypointDirection = Formation.FormationWaypointDirections.IsEmpty()
		                               ? FRotator::ZeroRotator
		                               : Formation.FormationWaypointDirections.Last();
	Group.AttackMoveSettings = Formation.AttackMoveSettings;
	Group.AttackMoveSettings.MaxStragglerWaitSeconds = 0.f;
	return true;
}

void UEnemyFormationController::StartPendingStragglerGroups()
{
	if (M_PendingStragglerGroups.IsEmpty())
	{
		return;
	}
	// Moved out first: starting a formation never adds groups, but the list must not change while it is read.
	TArray<FPendingStragglerGroup> Groups = MoveTemp(M_PendingStragglerGroups);
	M_PendingStragglerGroups.Reset();
	for (const FPendingStragglerGroup& Group : Groups)
	{
		TArray<ASquadController*> SquadControllers;
		TArray<ATankMaster*> TankMasters;
		FVector LocationSum = FVector::ZeroVector;
		int32 UnitCount = 0;
		for (const TWeakObjectPtr<AActor>& WeakUnit : Group.Units)
		{
			AActor* Unit = WeakUnit.Get();
			if (not RTSFunctionLibrary::RTSIsValid(Unit))
			{
				continue;
			}
			if (ASquadController* SquadController = Cast<ASquadController>(Unit))
			{
				SquadControllers.Add(SquadController);
			}
			else if (ATankMaster* TankMaster = Cast<ATankMaster>(Unit))
			{
				TankMasters.Add(TankMaster);
			}
			else
			{
				continue;
			}
			LocationSum += Unit->GetActorLocation();
			++UnitCount;
		}
		if (UnitCount == 0 || Group.Waypoints.IsEmpty())
		{
			continue;
		}
		constexpr int32 StragglerFormationWidth = 3;
		constexpr float StragglerFormationOffsetMlt = 1.f;
		MoveAttackMoveFormationToLocation(SquadControllers, TankMasters, Group.Waypoints, Group.FinalWaypointDirection,
		                                  StragglerFormationWidth, StragglerFormationOffsetMlt,
		                                  Group.AttackMoveSettings, LocationSum / UnitCount);
	}
}

void UEnemyFormationController::OnCompleteFormationReached(FFormationData* Formation)
{
	Formation->CurrentWaypointIndex++;
	Formation->M_NextWaypointWaitLogTimeSeconds = -1.f;
	Formation->M_WaypointWaitStartSeconds = -1.f;
	Formation->M_LegStartSeconds = -1.f;
	// The other half of RTS_FORMATION_WAIT: without it a log cannot tell a group that went on from one that died.
	UE_LOG(LogTemp, Log, TEXT("RTS_FORMATION_NEXT formation %d done with waypoint %d/%d, units=%d"), Formation->FormationID,
	       Formation->CurrentWaypointIndex, Formation->FormationWaypoints.Num(), Formation->FormationUnits.Num());
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordFormationWaypointAdvance(*Formation);
#endif
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		DebugFormationReached(Formation);
	}
	if (Formation->CurrentWaypointIndex >= Formation->FormationWaypoints.Num())
	{
		OnFormationReachedFinalDestination(Formation);
		return;
	}
	const FVector& NextWaypoint = Formation->FormationWaypoints[Formation->CurrentWaypointIndex];
	const FRotator& NextWaypointDirection = Formation->FormationWaypointDirections[Formation->CurrentWaypointIndex];
	for (auto& EachUnit : Formation->FormationUnits)
	{
		if (not EachUnit.IsValidFormationUnit())
		{
			continue;
		}
		MoveUnitToWayPoint(EachUnit, NextWaypoint, NextWaypointDirection, Formation->FormationID);
	}
}

void UEnemyFormationController::OnFormationReachedFinalDestination(FFormationData* Formation)
{
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_RecordFinalDestination(*Formation);
#endif
	if (M_ActiveFormations.Num() == 0)
	{
		GetWorld()->GetTimerManager().ClearTimer(M_FormationCheckTimerHandle);
	}
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		Debug("Formation reached FINAL destination!");
	}
	RegisterValidFormationUnitsAsIdle(*Formation);
	int32 InvalidUnitsInFormation = 0;
	for (auto EachUnit : Formation->FormationUnits)
	{
		// Without the check a unit that was destroyed meanwhile is read from freed memory.
		AActor* UnitAsActor = EachUnit.IsValidFormationUnit() ? EachUnit.Unit->GetOwnerActor() : nullptr;
		if (RTSFunctionLibrary::RTSIsValid(UnitAsActor))
		{
			// Create delegate and bind to UFUNCTION
			FScriptDelegate DestroyedDelegate;
			DestroyedDelegate.BindUFunction(this, FName("OnFormationUnitDiedPostReachFinal"));

			UnitAsActor->OnDestroyed.AddUnique(DestroyedDelegate);
			continue;
		}
		InvalidUnitsInFormation++;
	}
	if (InvalidUnitsInFormation > 0)
	{
		OnFormationUnitInvalidAddBackSupply(InvalidUnitsInFormation);
	}
	// remove only after we iterated otherwise we have dead mem.
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	ShippingTest_MarkFormationInactive(
		Formation->FormationID,
		EEnemyAIShippingFormationEndReason::FinalDestination);
#endif
	M_ActiveFormations.Remove(Formation->FormationID);
}

void UEnemyFormationController::RegisterValidFormationUnitsAsIdle(const FFormationData& Formation)
{
	if (Formation.bIsRandomPatrolWithAttackMoveFormation)
	{
		return;
	}

	if (not EnsureEnemyControllerIsValid())
	{
		return;
	}

	UEnemyDirectControlComponent* EnemyDirectControlComponent = M_EnemyController->GetEnemyDirectControlComponent();
	if (not IsValid(EnemyDirectControlComponent))
	{
		RTSFunctionLibrary::ReportError(TEXT("EnemyDirectControlComponent is invalid in RegisterValidFormationUnitsAsIdle."));
		return;
	}

	TArray<AActor*> ValidFormationUnits;
	for (const FFormationUnitData& FormationUnit : Formation.FormationUnits)
	{
		if (not FormationUnit.IsValidFormationUnit())
		{
			continue;
		}

		AActor* UnitActor = FormationUnit.Unit->GetOwnerActor();
		if (RTSFunctionLibrary::RTSIsValid(UnitActor))
		{
			ValidFormationUnits.Add(UnitActor);
		}
	}

	EnemyDirectControlComponent->RegisterDirectControlUnits(ValidFormationUnits);
}

void UEnemyFormationController::InitFormationOffsets(
	FFormationData& OutFormationData,
	const TMap<TWeakInterfacePtr<ICommands>, float>& RadiusMap,
	const int32 MaxFormationWidth, const float FormationOffSetMlt) const
{
	TArray<TWeakInterfacePtr<ICommands>> Units = GatherFormationUnits(RadiusMap);
	const int32 TotalUnits = Units.Num();
	OutFormationData.FormationUnits.Empty(TotalUnits);

	// To place rows behind each other.
	float AccumulatedRowOffset = 0.f;
	int32 NextUnitIndex = 0;

	while (NextUnitIndex < TotalUnits)
	{
		const int32 UnitsThisRow = FMath::Min(MaxFormationWidth, TotalUnits - NextUnitIndex);

		// 1) collect radii for this row
		TArray<float> RowRadii = GatherRowRadii(Units, NextUnitIndex, UnitsThisRow, RadiusMap);

		// 2) figure out how far back the *next* row will sit
		const float MaxRowRadius = ComputeMaxRadiusInRow(RowRadii);

		// 3) place each unit in this row
		for (int32 Column = 0; Column < UnitsThisRow; ++Column, ++NextUnitIndex)
		{
			FFormationUnitData UnitData;
			UnitData.Unit = Units[NextUnitIndex];
			UnitData.Offset = ComputeOffsetForUnit(AccumulatedRowOffset, Column, RowRadii, FormationOffSetMlt);
			OutFormationData.FormationUnits.Add(UnitData);
		}

		AccumulatedRowOffset += MaxRowRadius;
	}
}


#include "EnemyStartFormation.inl"

void UEnemyFormationController::DebugDrawFormation(const FFormationData& Formation) const
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		UWorld* World = GetWorld();
		if (not World)
		{
			return;
		}

		const int32 WPIndex = Formation.CurrentWaypointIndex;
		if (not Formation.FormationWaypoints.IsValidIndex(WPIndex) ||
			not Formation.FormationWaypointDirections.IsValidIndex(WPIndex))
		{
			return;
		}

		// 1) Red sphere at the raw waypoint
		const FVector WaypointLocation = Formation.FormationWaypoints[WPIndex];

		const FRotator WaypointDirection = Formation.FormationWaypointDirections[WPIndex];

		for (const FFormationUnitData& UnitData : Formation.FormationUnits)
		{
			if (not UnitData.IsValidFormationUnit())
			{
				continue;
			}

			// 2) Green sphere at the unprojected offset‐location
			const FVector OffsetLocation =
				WaypointLocation + WaypointDirection.RotateVector(UnitData.Offset);

			// 3) Purple sphere at the navmesh‐projected point
			const FVector ProjectedLocation =
				ProjectLocationOnNavMesh(OffsetLocation, /*Radius=*/0.f, /*bZ=*/false);

			// 4) Draw the unit’s name 100 units above that point
			const FString UnitName = UnitData.Unit->GetOwnerName();
			const FVector TextLocation = ProjectedLocation + FVector(0.f, 0.f, 100.f);
			DrawDebugString(World, TextLocation, UnitName, nullptr, FColor::White, 10.f, false);
		}
	}
}

bool UEnemyFormationController::GetIsFormationUnitIdle(const FFormationUnitData& Unit) const
{
	if (not Unit.IsValidFormationUnit())
	{
		return false;
	}
	if (Unit.Unit->GetActiveCommandID() == EAbilityID::IdIdle)
	{
		const FString UnitName = Unit.Unit->GetOwnerName();
		const FVector UnitLocation = Unit.Unit->GetOwnerLocation() + FVector(0.f, 0.f, 200.f);
		if (Unit.bHasReachedNextDestination)
		{
			if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
			{
				DebugStringAtLocation("Unit idle but actually waiting for other units. ", UnitLocation,
				                      FColor::Orange, 8.f);
			}
			return false;
		}
		if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
		{
			DebugStringAtLocation("Formation Unit Idle" + UnitName, UnitLocation,
			                      FColor::Red, 8.f);
		}
		return true;
	}
	return false;
}

void UEnemyFormationController::OnFormationUnitIdleReorderMove(FFormationUnitData& FormationUnit,
                                                               const FVector& WaypointLocation,
                                                               const FRotator& WaypointDirection,
                                                               const int32 FormationID)
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		Debug("Formation unit idle -> reorder movement to waypoint.");
	}
	TeleportFormationUnitInWayPointDirection(FormationUnit, WaypointLocation, WaypointDirection);

	if (FormationUnit.MovementCompleteHandle.IsValid())
	{
		// Unbind the delegate for this unit as the move to way point will bind a new one.
		FormationUnit.Unit->OnUnitIdleAndNoNewCommandsDelegate.Remove(FormationUnit.MovementCompleteHandle);
	}
	// Move the unit to the projected location.
	MoveUnitToWayPoint(FormationUnit, WaypointLocation, WaypointDirection, FormationID);
}

void UEnemyFormationController::TeleportFormationUnitInWayPointDirection(
	const FFormationUnitData& FormationUnit, const FVector& WaypointLocation, const FRotator& WaypointDirection) const
{
	using DeveloperSettings::GamePlay::Navigation::EnemyFormationPositionProjectionExtent;

	if (not FormationUnit.IsValidFormationUnit())
	{
		return;
	}
	UObject* Unit = FormationUnit.Unit.GetObject();
	if (AActor* UnitAsActor = Cast<AActor>(Unit))
	{
		FVector TeleportLocation = UnitAsActor->GetActorLocation();
		const FVector HalvedOffset = FormationUnit.Offset / 2.f;
		TeleportLocation += WaypointDirection.RotateVector(HalvedOffset);
		TeleportLocation = ProjectLocationOnNavMesh(TeleportLocation, EnemyFormationPositionProjectionExtent, false);
		if (not EnemyFormationVehicles::GetIsClearOfVehicles(UnitAsActor, TeleportLocation))
		{
			return;
		}
		UnitAsActor->SetActorLocation(TeleportLocation, false, nullptr, ETeleportType::ResetPhysics);
		return;
	}
	RTSFunctionLibrary::ReportError("Could not cast formation unit to actor for teleportation."
		"\n See UEnemyFormationController::TeleportFormationUnitInWayPointDirection");
}

void UEnemyFormationController::CleanupInvalidFormations()
{
	TArray<int32> ToRemove;

	for (auto& Pair : M_ActiveFormations)
	{
		FFormationData& Formation = Pair.Value;
		int32 RemovedCount = 0;

		// Collect & remove all dead units in one go
		for (int32 i = Formation.FormationUnits.Num() - 1; i >= 0; --i)
		{
			if (not Formation.FormationUnits[i].IsValidFormationUnit())
			{
				Formation.FormationUnits.RemoveAtSwap(i);
				++RemovedCount;
			}
		}

		// Single refund equal to the number of removed units
		if (RemovedCount > 0)
		{
			if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
			{
				Debug("Removing invalid units: gaining supplies: " + FString::FromInt(RemovedCount));
			}
			RefundUnitWaveSupply(RemovedCount);
		}

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
		ShippingTest_UpdateFormationState(Formation);
#endif

		if (Formation.FormationUnits.IsEmpty())
		{
			ToRemove.Add(Formation.FormationID);
		}
	}

	for (int32 ID : ToRemove)
	{
#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
		ShippingTest_MarkFormationInactive(
			ID,
			EEnemyAIShippingFormationEndReason::InvalidUnits);
#endif
		M_ActiveFormations.Remove(ID);
	}
}


void UEnemyFormationController::OnFormationUnitInvalidAddBackSupply(const int32 AmountFormationUnitsInvalid)
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		Debug("Formation Units got invalid providing back supply: " + FString::FromInt(AmountFormationUnitsInvalid));
	}
	RefundUnitWaveSupply(AmountFormationUnitsInvalid);
}

void UEnemyFormationController::OnFormationUnitDiedPostReachFinal(AActor* DestroyedActor)
{
	if (not EnsureEnemyControllerIsValid())
	{
		return;
	}
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		Debug("Formation unit got invalid after reaching final destination, provide back supply.");
	}
	// Provide back the wave supply after the unit finished its formation movement and died later.
	RefundUnitWaveSupply(1);
}

void UEnemyFormationController::RefundUnitWaveSupply(const int32 AmountToRefund)
{
	if (not EnsureEnemyControllerIsValid())
	{
		return;
	}
	M_EnemyController->AddToWaveSupply(AmountToRefund);
}


TArray<TWeakInterfacePtr<ICommands>> UEnemyFormationController::GatherFormationUnits(
	const TMap<TWeakInterfacePtr<ICommands>, float>& RadiusMap) const
{
	TArray<TWeakInterfacePtr<ICommands>> Units;
	Units.Reserve(RadiusMap.Num());
	for (const auto& Pair : RadiusMap)
	{
		Units.Add(Pair.Key);
	}
	return Units;
}

TArray<float> UEnemyFormationController::GatherRowRadii(
	const TArray<TWeakInterfacePtr<ICommands>>& Units,
	const int32 StartIndex,
	const int32 UnitsInRow,
	const TMap<TWeakInterfacePtr<ICommands>, float>& RadiusMap) const
{
	TArray<float> RowRadii;
	RowRadii.Reserve(UnitsInRow);
	for (int32 i = 0; i < UnitsInRow; ++i)
	{
		const auto& UnitKey = Units[StartIndex + i];
		RowRadii.Add(RadiusMap[UnitKey]);
	}
	return RowRadii;
}

float UEnemyFormationController::ComputeMaxRadiusInRow(const TArray<float>& RowRadii) const
{
	float MaxRadius = 0.f;
	for (const float Radius : RowRadii)
	{
		MaxRadius = FMath::Max(MaxRadius, Radius);
	}
	return MaxRadius;
}

FVector UEnemyFormationController::ComputeOffsetForUnit(
	const float RowBackOffset,
	const int32 ColumnIndex,
	const TArray<float>& RowRadii, const float FormationOffsetMlt) const
{
	// X = negative forward to Place rows behind eachother.
	float XOffset = -RowBackOffset;

	// Y = lateral: center (0), then left, then right...
	float YOffset = 0.f;
	if (ColumnIndex == 1)
	{
		// left of the lead unit
		YOffset = -FMath::Max(RowRadii[0], RowRadii[1]);
	}
	else if (ColumnIndex > 1)
	{
		// to the right of the lead unit
		YOffset = FMath::Max(RowRadii[0], RowRadii[ColumnIndex]);
	}
	const float Mlt = FMath::Max(1.f, FormationOffsetMlt);

	return FVector(XOffset, YOffset, 0.f) * Mlt;
}

bool UEnemyFormationController::TeleportActorWithCheck(AActor* ValidUnit, const FVector& TeleportLocation,
                                                       const FRotator& TeleportRotation) const
{
	return true;
}

void UEnemyFormationController::Debug(const FString& Message)
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(Message, FColor::Purple);
	}
}

void UEnemyFormationController::DebugFormationReached(FFormationData* ReachedFormation) const
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		const FVector Location = ReachedFormation->GetFormationUnitLocation() + FVector(0.f, 0.f, 400.f);
		DebugStringAtLocation("Formation reached a location", Location, FColor::Green, 10);
	}
}

void UEnemyFormationController::DebugStringAtLocation(const FString& Message, const FVector& Location,
                                                      const FColor& Color, float Duration) const
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		DrawDebugString(GetWorld(), Location, Message, nullptr, Color, Duration, false);
	}
}

void UEnemyFormationController::DebugTeleportAttempt(const FColor& TpColor, const FVector& Location) const
{
	const float Radius = 100.f;
	DrawDebugSphere(GetWorld(), Location, Radius, 12, TpColor, false, 5.f);
}

void UEnemyFormationController::AttemptUnstuckWithTeleport(FFormationUnitData& FormationUnit,
                                                             const FVector& WaypointLocation,
                                                             const FRotator& WaypointDirection,
                                                             UNavigationSystemV1* NavSys)
{
	if (TryTeleportStuckFormationUnit(FormationUnit, WaypointLocation, WaypointDirection, NavSys))
	{
		FormationUnit.StuckCounts = 0;
		FormationUnit.bPreviousStuckTeleportsFailed = false;
		DebugFormationUnitJustTeleported(FormationUnit, WaypointLocation);
	}
	else if (not TryRescueStuckVehicle(FormationUnit, WaypointLocation, WaypointDirection))
	{
		FormationUnit.bPreviousStuckTeleportsFailed = true;
		DebugFormationUnitJustTeleported_AndFailed(FormationUnit, WaypointLocation);
	}
	
}

bool UEnemyFormationController::TryRescueStuckVehicle(FFormationUnitData& FormationUnit,
                                                      const FVector& WaypointLocation,
                                                      const FRotator& WaypointDirection) const
{
	auto* const Tank = Cast<ATankMaster>(FormationUnit.Unit->GetOwnerActor());
	if (not IsValid(Tank))
	{
		return false;
	}
	const FVector Before = Tank->GetActorLocation();
	const FVector Goal = GetFormationUnitRawWaypointLocation(FormationUnit, WaypointLocation, WaypointDirection);
	const bool bStepOn = FormationUnit.StuckCounts >= EnemyFormationConstants::StuckCountsUntilStepOn;
	const FStringView Result = FCoopVehicleRescue::Free(*Tank, Goal, bStepOn, FormationUnit.StuckCounts);
	const FVector After = Tank->GetActorLocation();
	UE_LOG(LogTemp, Display, TEXT("RTS_FORMATION_RESCUE %s stuck=%d result=%s from=%s to=%s"), *Tank->GetName(),
	       FormationUnit.StuckCounts, Result.GetData(), *Before.ToCompactString(), *After.ToCompactString());
	if (Result == TEXTVIEW("climbed_out") || Result == TEXTVIEW("stepped_on"))
	{
		FormationUnit.StuckCounts = 0;
		FormationUnit.M_LastKnownLocation = After;
	}
	else if (Result != TEXTVIEW("way_open") && Result != TEXTVIEW("hemmed_in"))
	{
		// Still in a dead end: the next check looks at other places.
		return false;
	}
	// There is a way, so it must get its order again; without this it stood idle until its formation left it behind.
	FormationUnit.bPreviousStuckTeleportsFailed = false;
	return true;
}

void UEnemyFormationController::AttemptUnStuckSquad(const FFormationUnitData& FormationUnit) const
{
	FormationUnit.Unit->UnstuckSquadMoveUp(EnemyFormationConstants::TeleportSquadUnitsUnStuckHeight);
}
