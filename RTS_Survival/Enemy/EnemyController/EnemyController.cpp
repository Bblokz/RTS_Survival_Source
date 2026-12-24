// Copyright (C) Bas Blokzijl - All rights reserved.
#include "EnemyController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFieldConstructionComponent/EnemyFieldConstructionComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyNavigationAIComponent/EnemyNavigationAIComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyRetreatController/EnemyRetreatController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAIComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyRetreatController/EnemyRetreatData.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/EnemyWaves/EnemyWaveController.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
namespace EnemyControllerFieldConstruction
{
	struct FFieldConstructionSpawnRequest
	{
		FTrainingOption TrainingOption;
		FVector SpawnLocation = FVector::ZeroVector;
	};
	struct FFieldConstructionSpawnContext
	{
		TWeakObjectPtr<AEnemyController> EnemyController = nullptr;
		// Weak: a squad can die while the rest of its wave is still spawning.
		TArray<TWeakObjectPtr<ASquadController>> SpawnedSquadControllers;
		TArray<FVector> ConstructionLocations;
		FFindAddtionalLocationsStrategy AdditionalLocationsStrategy;
		EFieldConstructionStrategy Strategy = EFieldConstructionStrategy::None;
		int32 PendingSpawnCount = 0;
		bool bHasCompleted = false;
		void RegisterSpawnedActor(AActor* SpawnedActor)
		{
			if (not IsValid(SpawnedActor))
			{
				RTSFunctionLibrary::ReportError(
					"Field construction wave spawn failed: Spawned actor was invalid.");
				return;
			}
			ASquadController* SquadController = Cast<ASquadController>(SpawnedActor);
			if (not IsValid(SquadController))
			{
				RTSFunctionLibrary::ReportError(
					"Field construction wave spawn failed: Expected SquadController actor.");
				SpawnedActor->Destroy();
				return;
			}
			if (EnemyController.IsValid())
			{
				EnemyController->LogSpawnedUnitOwnerMismatch(SquadController);
			}
			SpawnedSquadControllers.Add(SquadController);
		}
		void RegisterSpawnFailure()
		{
			RTSFunctionLibrary::ReportError("Field construction wave spawn request failed.");
		}
		TArray<ASquadController*> GetLivingSquadControllers() const
		{
			TArray<ASquadController*> LivingSquadControllers;
			for (const TWeakObjectPtr<ASquadController>& SquadController : SpawnedSquadControllers)
			{
				if (SquadController.IsValid())
				{
					LivingSquadControllers.Add(SquadController.Get());
				}
			}
			return LivingSquadControllers;
		}
		void NotifySpawnComplete()
		{
			PendingSpawnCount--;
			if (PendingSpawnCount > 0 || bHasCompleted)
			{
				return;
			}
			bHasCompleted = true;
			if (EnemyController.IsValid())
			{
				EnemyController->CreateFieldConstructionOrder(
					GetLivingSquadControllers(),
					ConstructionLocations,
					AdditionalLocationsStrategy,
					Strategy);
			}
			Cleanup();
		}

		void Cleanup()
		{
			SpawnedSquadControllers.Empty();
			ConstructionLocations.Empty();
			PendingSpawnCount = 0;
		}
	};
}

AEnemyController::AEnemyController(const FObjectInitializer& ObjectInitializer)
	: AActorObjectsMaster(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	M_FormationController = CreateDefaultSubobject<UEnemyFormationController>(TEXT("FormationController"));
	M_WaveController = CreateDefaultSubobject<UEnemyWaveController>(TEXT("WaveController"));
	M_FieldConstructionComponent = CreateDefaultSubobject<UEnemyFieldConstructionComponent>(
		TEXT("FieldConstructionComponent"));
	M_EnemyNavigationAIComponent = CreateDefaultSubobject<UEnemyNavigationAIComponent>(
		TEXT("EnemyNavigationAIComponent"));
	M_EnemyStrategicAIComponent = CreateDefaultSubobject<UEnemyStrategicAIComponent>(TEXT("EnemyStrategicAIComponent"));
	M_EnemyRetreatController = CreateDefaultSubobject<UEnemyRetreatController>(TEXT("EnemyRetreatController"));
	M_EnemyDirectControlComponent = CreateDefaultSubobject<UEnemyDirectControlComponent>(
		TEXT("EnemyDirectControlComponent"));
	M_EnemyGlobalAbilitiesManager = CreateDefaultSubobject<UGlobalAbilitiesManager>(TEXT("EnemyGlobalAbilitiesManager"));
	M_EnemyUnitAbilityAIComponent = CreateDefaultSubobject<UEnemyUnitAbilityAIComponent>(
		TEXT("EnemyUnitAbilityAIComponent"));
	M_EnemyBaseTrenchComponent = CreateDefaultSubobject<UEnemyBaseTrenchComponent>(TEXT("EnemyBaseTrenchComponent"));
	CacheGenerationSeedFromGameInstance();
	if (M_FormationController)
	{
		M_FormationController->InitFormationController(this);
	}
	if (M_WaveController)
	{
		M_WaveController->InitWaveController(this);
	}
	if (M_FieldConstructionComponent)
	{
		M_FieldConstructionComponent->InitFieldConstructionComponent(this);
	}
	if (M_EnemyNavigationAIComponent)
	{
		M_EnemyNavigationAIComponent->InitNavigationAIComponent(this);
	}

	if (M_EnemyRetreatController)
	{
		M_EnemyRetreatController->InitRetreatController(this);
	}
}

int32 AEnemyController::GetControlledPlayer() const
{
	return ControlledPlayer;
}

int32 AEnemyController::GetSpawnOwnerOverride() const
{
	return FRTSUnitOwnerSpawning::GetOwnerOverrideForAIPlayer(ControlledPlayer);
}

bool AEnemyController::GetCanControlUnit(const AActor* Unit) const
{
	const int32 UnitOwner = FRTSPlayers::GetOwningPlayerOfActor(Unit);
	if (FRTSPlayers::HasMatchRoles())
	{
		return UnitOwner == ControlledPlayer && FRTSPlayers::IsValidAIPlayer(ControlledPlayer);
	}
	const bool bIsUnitOfOtherAIPlayer = FRTSPlayers::IsValidAIPlayer(UnitOwner) && UnitOwner != ControlledPlayer;
	return not bIsUnitOfOtherAIPlayer;
}

void AEnemyController::LogSpawnedUnitOwnerMismatch(const AActor* SpawnedUnit) const
{
	if (not IsValid(SpawnedUnit))
	{
		return;
	}
	const URTSComponent* RTSComponent = SpawnedUnit->FindComponentByClass<URTSComponent>();
	if (not IsValid(RTSComponent) || RTSComponent->GetOwningPlayer() == ControlledPlayer)
	{
		return;
	}
	// Not an error: the first AI player's units keep the owner of their Blueprint, as convoys also only log.
	UE_LOG(LogTemp, Warning, TEXT("Enemy controller of player %d spawned %s, which is owned by player %d."),
	       ControlledPlayer, *SpawnedUnit->GetName(), RTSComponent->GetOwningPlayer());
}

UStochasticDecisionTree* AEnemyController::GetStrategicDecisionTree()
{
	return M_StochasticDecisionTree;
}

UGlobalAbilitiesManager* AEnemyController::GetGlobalAbilitiesManager()
{
	return M_EnemyGlobalAbilitiesManager;
}

void AEnemyController::SetAllowDirectControlStochasticDecisionTree(const bool bAllow)
{
	UEnemyStrategicAIComponent* const StrategicAIComponent = GetEnemyStrategicAIComponent();
	if (not IsValid(StrategicAIComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Failed to set allow direct control for stochastic decision tree: Invalid strategic AI component.");
		return;
	}

	FStrategicAIBlackboard& StrategicAIBlackboard = StrategicAIComponent->GetEditableStrategicAIBlackboard();
	StrategicAIBlackboard.StrategicAIMissionSettings.bAllowDirectControlStochasticDecisionTree = bAllow;
}

void AEnemyController::ApplyMissionTraining(const FEnemyMissionTrainingOverride& Override)
{
	M_EnemyAIMissionSettings.bAllowUnitTraining = Override.bAllowUnitTraining;
	M_EnemyAIMissionSettings.RestrictTrainingToSquads = Override.Squads;
	M_EnemyAIMissionSettings.RestrictTrainingToTanks = Override.Tanks;
	M_EnemyAIMissionSettings.MinUnitsTrainedPerBatch = FMath::Max(1, Override.MinUnitsTrainedPerBatch);
	M_EnemyAIMissionSettings.MaxUnitsTrainedPerBatch = FMath::Max(M_EnemyAIMissionSettings.MinUnitsTrainedPerBatch,
	                                                              Override.MaxUnitsTrainedPerBatch);
	M_EnemyAIMissionSettings.MaxAliveBuildingTrainedUnits = FMath::Max(0, Override.MaxAliveBuildingTrainedUnits);
	M_EnemyLevelTraining.TrainingPointsPerMinute = FMath::Max(0.f, Override.TrainingPointsPerMinute);
	M_EnemyLevelTraining.TrainingPointsStart = FMath::Max(0, Override.TrainingPointsStart);
	// The mission's units train at the buildings of their kind whatever tech level the map files them under.
	for (const ESquadSubtype Squad : Override.Squads)
	{
		M_EnemyLevelTraining.BasicInfantryOptions.TrainableSquadSubtypes.AddUnique(Squad);
	}
	for (const ETankSubtype Tank : Override.Tanks)
	{
		M_EnemyLevelTraining.LightTankOptions.TrainableTankSubtypes.AddUnique(Tank);
	}

	UEnemyStrategicAIComponent* const StrategicAIComponent = GetEnemyStrategicAIComponent();
	if (not IsValid(StrategicAIComponent))
	{
		RTSFunctionLibrary::ReportError("ApplyMissionTraining: invalid strategic AI component; the running AI keeps "
			"its old training settings.");
		return;
	}
	StrategicAIComponent->GetEditableStrategicAIBlackboard().StrategicAIMissionSettings = M_EnemyAIMissionSettings;
	FEnemyStrategicTrainingState& TrainingState = StrategicAIComponent->GetEditableEnemyTrainingState();
	TrainingState.EnemyLevelTraining.TrainingPointsPerMinute = M_EnemyLevelTraining.TrainingPointsPerMinute;
	TrainingState.EnemyLevelTraining.BasicInfantryOptions.TrainableSquadSubtypes =
		M_EnemyLevelTraining.BasicInfantryOptions.TrainableSquadSubtypes;
	TrainingState.EnemyLevelTraining.LightTankOptions.TrainableTankSubtypes =
		M_EnemyLevelTraining.LightTankOptions.TrainableTankSubtypes;
	TrainingState.TrainingPoints = M_EnemyLevelTraining.TrainingPointsStart;
	TrainingState.TrainingPointIncomeRemainder = 0.f;
}

void AEnemyController::MoveFormationToLocation(const TArray<ASquadController*>& SquadControllers,
                                               const TArray<ATankMaster*>& TankMasters,
                                               const TArray<FVector>& Waypoints,
                                               const FRotator& FinalWaypointDirection,
                                               const int32 MaxFormationWidth,
                                               const float FormationOffsetMlt,
                                               const FVector& AverageSpawnLocation)
{
	if (not GetIsValidFormationController())
	{
		return;
	}
	M_FormationController->MoveFormationToLocation(
		SquadControllers,
		TankMasters,
		Waypoints,
		FinalWaypointDirection,
		MaxFormationWidth,
		FormationOffsetMlt,
		AverageSpawnLocation);
}

void AEnemyController::CreateAttackWave(const EEnemyWaveType WaveType, const TArray<FAttackWaveElement>& WaveElements,
                                        const float WaveInterval, const float IntervalVarianceFraction,
                                        const TArray<FVector>& Waypoints,
                                        const FRotator& FinalWaypointDirection, const int32 MaxFormationWidth,
                                        const bool bInstantStart,
                                        AActor* WaveCreator, TArray<AActor*> WaveTimerAffectingBuildings,
                                        const float PerAffectingBuildingTimerFraction, const
                                        float FormationOffsetMultiplier)
{
	TArray<TWeakObjectPtr<AActor>> WeakBuildings;
	for (AActor* Building : WaveTimerAffectingBuildings)
	{
		WeakBuildings.Add(Building);
	}
	if (not GetIsValidWaveController())
	{
		return;
	}
	M_WaveController->StartNewAttackWave(
		WaveType, WaveElements, WaveInterval, IntervalVarianceFraction, Waypoints,
		FinalWaypointDirection, MaxFormationWidth, bInstantStart, WaveCreator, WeakBuildings,
		PerAffectingBuildingTimerFraction, FormationOffsetMultiplier);
}

void AEnemyController::CreateSingleAttackWave(
	const EEnemyWaveType WaveType,
	const TArray<FAttackWaveElement>& WaveElements,
	const TArray<FVector>& Waypoints,
	const FRotator& FinalWaypointDirection,
	const int32 MaxFormationWidth,
	const float TimeTillWave,
	AActor* WaveCreator, const float FormationOffsetMultiplier)
{
	if (not GetIsValidWaveController())
	{
		return;
	}
	const float ClampedTimeTillWave = FMath::Max(TimeTillWave, 0.f);
	M_WaveController->StartSingleAttackWave(
		WaveType,
		WaveElements,
		Waypoints,
		FinalWaypointDirection,
		MaxFormationWidth,
		ClampedTimeTillWave,
		WaveCreator,
		FormationOffsetMultiplier);
}

void AEnemyController::CreateAttackMoveWave(
	const EEnemyWaveType WaveType,
	const TArray<FAttackWaveElement>& WaveElements,
	const float WaveInterval,
	const float IntervalVarianceFraction,
	const TArray<FVector>& Waypoints,
	const FRotator& FinalWaypointDirection,
	const int32 MaxFormationWidth,
	const bool bInstantStart,
	AActor* WaveCreator,
	TArray<AActor*> WaveTimerAffectingBuildings,
	const float PerAffectingBuildingTimerFraction,
	const float FormationOffsetMultiplier,
	const float HelpOffsetRadiusMltMax,
	const float HelpOffsetRadiusMltMin,
	const float MaxAttackTimeBeforeAdvancingToNextWayPoint,
	const int32 MaxTriesFindNavPointForHelpOffset,
	const float ProjectionScale)
{
	TArray<TWeakObjectPtr<AActor>> WeakBuildings;
	for (AActor* Building : WaveTimerAffectingBuildings)
	{
		WeakBuildings.Add(Building);
	}
	if (not GetIsValidWaveController())
	{
		return;
	}

	M_WaveController->StartNewAttackMoveWave(
		WaveType,
		WaveElements,
		WaveInterval,
		IntervalVarianceFraction,
		Waypoints,
		FinalWaypointDirection,
		MaxFormationWidth,
		bInstantStart,
		WaveCreator,
		WeakBuildings,
		PerAffectingBuildingTimerFraction,
		FormationOffsetMultiplier,
		HelpOffsetRadiusMltMax,
		HelpOffsetRadiusMltMin,
		MaxAttackTimeBeforeAdvancingToNextWayPoint,
		MaxTriesFindNavPointForHelpOffset,
		ProjectionScale);
}

void AEnemyController::CreateSingleAttackMoveWave(
	const EEnemyWaveType WaveType,
	const TArray<FAttackWaveElement>& WaveElements,
	const TArray<FVector>& Waypoints,
	const FRotator& FinalWaypointDirection,
	const int32 MaxFormationWidth,
	const float TimeTillWave,
	AActor* WaveCreator,
	const float FormationOffsetMultiplier,
	const float HelpOffsetRadiusMltMax,
	const float HelpOffsetRadiusMltMin,
	const float MaxAttackTimeBeforeAdvancingToNextWayPoint,
	const int32 MaxTriesFindNavPointForHelpOffset,
	const float ProjectionScale)
{
	if (not GetIsValidWaveController())
	{
		return;
	}

	const float ClampedTimeTillWave = FMath::Max(TimeTillWave, 0.f);
	M_WaveController->StartSingleAttackMoveWave(
		WaveType,
		WaveElements,
		Waypoints,
		FinalWaypointDirection,
		MaxFormationWidth,
		ClampedTimeTillWave,
		WaveCreator,
		FormationOffsetMultiplier,
		HelpOffsetRadiusMltMax,
		HelpOffsetRadiusMltMin,
		MaxAttackTimeBeforeAdvancingToNextWayPoint,
		MaxTriesFindNavPointForHelpOffset,
		ProjectionScale);
}

void AEnemyController::CreateSingleRandomPatrolWithAttackMoveWave(
	const TArray<FVector>& SpawnLocations,
	const TArray<FTrainingOption>& TrainingOptions,
	const TArray<FVector>& PatrolPoints,
	const int32 OverrideFirstPatrolPointIndex,
	const int32 AmountIterationsAtPatrolPoint,
	const float GuardTimePerPatrolPointIteration,
	const float GuardSphereRadius,
	const int32 MaxFormationWidth,
	const float TimeTillPatrol,
	const float FormationOffsetMultiplier,
	const float HelpOffsetRadiusMltMax,
	const float HelpOffsetRadiusMltMin,
	const float MaxAttackTimeBeforeAdvancingToNextWayPoint,
	const int32 MaxTriesFindNavPointForHelpOffset,
	const float ProjectionScale)
{
	if (not GetIsValidWaveController())
	{
		return;
	}
	if (SpawnLocations.IsEmpty() || TrainingOptions.IsEmpty() || PatrolPoints.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"CreateSingleRandomPatrolWithAttackMoveWave requires non-empty spawn locations, training options and patrol points.");
		return;
	}

	TArray<FAttackWaveElement> WaveElements;
	WaveElements.Reserve(SpawnLocations.Num());
	for (const FVector& SpawnLocation : SpawnLocations)
	{
		FAttackWaveElement WaveElement;
		WaveElement.SpawnLocation = SpawnLocation;
		WaveElement.UnitOptions = TrainingOptions;
		WaveElements.Add(WaveElement);
	}

	M_WaveController->StartSingleRandomPatrolWithAttackMoveWave(
		EEnemyWaveType::Wave_NoOwningBuilding,
		WaveElements,
		PatrolPoints,
		OverrideFirstPatrolPointIndex,
		AmountIterationsAtPatrolPoint,
		GuardTimePerPatrolPointIteration,
		GuardSphereRadius,
		MaxFormationWidth,
		TimeTillPatrol,
		nullptr,
		FormationOffsetMultiplier,
		HelpOffsetRadiusMltMax,
		HelpOffsetRadiusMltMin,
		MaxAttackTimeBeforeAdvancingToNextWayPoint,
		MaxTriesFindNavPointForHelpOffset,
		ProjectionScale);
}

int32 AEnemyController::StartWaveFromRequest(const FAttackWaveRequest& Request)
{
	if (not GetIsValidWaveController())
	{
		return INDEX_NONE;
	}
	return M_WaveController->StartWaveFromRequest(Request);
}

void AEnemyController::StopWave(const int32 WaveID)
{
	if (not GetIsValidWaveController())
	{
		return;
	}
	M_WaveController->StopWave(WaveID);
}

void AEnemyController::CreateFieldConstructionOrder(
	const TArray<ASquadController*>& SquadControllers,
	const TArray<FVector>& ConstructionLocations,
	const FFindAddtionalLocationsStrategy& AdditionalLocationsStrategy,
	const EFieldConstructionStrategy Strategy)
{
	if (not GetIsValidFieldConstructionComponent())
	{
		return;
	}

	M_FieldConstructionComponent->CreateFieldConstructionOrder(
		SquadControllers,
		ConstructionLocations,
		AdditionalLocationsStrategy,
		Strategy);
}

void AEnemyController::CreateFieldConstructionOrderFromWaveElements(
	const TArray<FAttackWaveElement>& WaveElements,
	const TArray<FVector>& ConstructionLocations,
	const FFindAddtionalLocationsStrategy& AdditionalLocationsStrategy,
	const EFieldConstructionStrategy Strategy)
{
	using namespace EnemyControllerFieldConstruction;

	if (not GetIsValidFieldConstructionComponent())
	{
		return;
	}

	if (WaveElements.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Field construction wave elements list is empty.");
		return;
	}

	ARTSAsyncSpawner* AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Field construction requires a valid async spawner.");
		return;
	}

	TArray<FFieldConstructionSpawnRequest> SpawnRequests;
	SpawnRequests.Reserve(WaveElements.Num());
	for (const FAttackWaveElement& WaveElement : WaveElements)
	{
		FTrainingOption PickedOption;
		if (not TryGetSeededTrainingOption(WaveElement, PickedOption))
		{
			continue;
		}

		SpawnRequests.Add({PickedOption, WaveElement.SpawnLocation});
	}

	if (SpawnRequests.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Field construction wave spawn requests are empty.");
		return;
	}

	TSharedPtr<FFieldConstructionSpawnContext> SpawnContext = MakeShared<FFieldConstructionSpawnContext>();
	SpawnContext->EnemyController = this;
	SpawnContext->ConstructionLocations = ConstructionLocations;
	SpawnContext->AdditionalLocationsStrategy = AdditionalLocationsStrategy;
	SpawnContext->Strategy = Strategy;
	SpawnContext->PendingSpawnCount = SpawnRequests.Num();

	TWeakPtr<FFieldConstructionSpawnContext> WeakSpawnContext = SpawnContext;
	TWeakObjectPtr<AEnemyController> WeakEnemyController(this);
	int32 SpawnRequestId = 0;
	for (const FFieldConstructionSpawnRequest& SpawnRequest : SpawnRequests)
	{
		const int32 CurrentSpawnRequestId = SpawnRequestId++;
		auto OnSpawned = [WeakSpawnContext](const FTrainingOption& TrainingOption, AActor* SpawnedActor,
		                                    const int32 SpawnRequestId)
		{
			static_cast<void>(TrainingOption);
			static_cast<void>(SpawnRequestId);

			const TSharedPtr<FFieldConstructionSpawnContext> PinnedSpawnContext = WeakSpawnContext.Pin();
			if (not PinnedSpawnContext.IsValid())
			{
				return;
			}

			PinnedSpawnContext->RegisterSpawnedActor(SpawnedActor);
			PinnedSpawnContext->NotifySpawnComplete();
		};

		if (not AsyncSpawner->AsyncSpawnOptionForPlayer(
			ControlledPlayer,
			SpawnRequest.TrainingOption,
			SpawnRequest.SpawnLocation,
			WeakEnemyController,
			CurrentSpawnRequestId,
			OnSpawned, FRotator::ZeroRotator, GetSpawnOwnerOverride()))
		{
			SpawnContext->RegisterSpawnFailure();
			SpawnContext->NotifySpawnComplete();
		}
	}
}

void AEnemyController::SetFieldConstructionOrderInterval(const float NewIntervalSeconds)
{
	if (not GetIsValidFieldConstructionComponent())
	{
		return;
	}

	M_FieldConstructionComponent->SetFieldConstructionOrderInterval(NewIntervalSeconds);
}

TArray<AActor*> AEnemyController::GetAllTankActorsInFormations() const
{
	return GetAllFormationActorsByUnitType(false);
}

TArray<AActor*> AEnemyController::GetAllSquadControllerActorsInFormations() const
{
	return GetAllFormationActorsByUnitType(true);
}

void AEnemyController::DebugAllActiveFormations() const
{
	if (not GetIsValidFormationController())
	{
		return;
	}
	M_FormationController->DebugAllActiveFormations();
}

void AEnemyController::MoveAttackMoveFormationToLocation(
	const TArray<ASquadController*>& SquadControllers,
	const TArray<ATankMaster*>& TankMasters,
	const TArray<FVector>& Waypoints,
	const FRotator& FinalWaypointDirection,
	const int32 MaxFormationWidth,
	const float FormationOffsetMlt,
	const FAttackMoveWaveSettings& AttackMoveSettings,
	const FVector& AverageSpawnLocation)
{
	if (not GetIsValidFormationController())
	{
		return;
	}

	M_FormationController->MoveAttackMoveFormationToLocation(
		SquadControllers,
		TankMasters,
		Waypoints,
		FinalWaypointDirection,
		MaxFormationWidth,
		FormationOffsetMlt,
		AttackMoveSettings,
		AverageSpawnLocation);
}

void AEnemyController::MoveRandomPatrolWithAttackMoveFormation(
	const TArray<ASquadController*>& SquadControllers,
	const TArray<ATankMaster*>& TankMasters,
	const TArray<FVector>& PatrolPoints,
	const int32 OverrideFirstPatrolPointIndex,
	const int32 AmountIterationsAtPatrolPoint,
	const float GuardTimePerPatrolPointIteration,
	const float GuardSphereRadius,
	const int32 MaxFormationWidth,
	const float FormationOffsetMlt,
	const FAttackMoveWaveSettings& AttackMoveSettings,
	const FVector& AverageSpawnLocation)
{
	if (not GetIsValidFormationController())
	{
		return;
	}

	M_FormationController->MoveRandomPatrolWithAttackMoveFormation(
		SquadControllers,
		TankMasters,
		PatrolPoints,
		OverrideFirstPatrolPointIndex,
		AmountIterationsAtPatrolPoint,
		GuardTimePerPatrolPointIteration,
		GuardSphereRadius,
		MaxFormationWidth,
		FormationOffsetMlt,
		AttackMoveSettings,
		AverageSpawnLocation);
}

void AEnemyController::RetreatAllFormations(
	const FVector& CounterattackLocation,
	const EPostRetreatCounterStrategy PostRetreatCounterStrategy,
	const float TileTillCounterAttackAfterLastRetreatingUnitReached,
	const float MaxTimeWaitTillCounterAttack)
{
	if (not GetIsValidFormationController() || not GetIsValidEnemyRetreatController())
	{
		return;
	}

	TArray<FFormationData> ActiveFormations;
	M_FormationController->GetActiveFormationData(ActiveFormations);
	if (ActiveFormations.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"No active formations found to retreat. \nAt AEnemyController::RetreatAllFormations()");
		return;
	}

	TArray<FRetreatElement> RetreatingSquadControllers;
	TArray<FRetreatElement> ReverseRetreatUnits;
	TArray<int32> FormationIDsToRemoveAfterRetreat;

	for (const FFormationData& Formation : ActiveFormations)
	{
		bool bHasIssuedRetreatOrderForFormation = false;
		// The average of spawn points spread over uneven ground can float off the navmesh; every retreat path to it
		// then fails. Retreat to the nearest navigable spot instead (the raw average is kept if nothing is found).
		bool bWasRetreatLocationProjected = false;
		const FVector ProjectedRetreatLocation = RTSFunctionLibrary::GetLocationProjected(
			this, Formation.AverageSpawnLocation, true, bWasRetreatLocationProjected);
		const FVector RetreatLocation = bWasRetreatLocationProjected
			                                ? ProjectedRetreatLocation
			                                : Formation.AverageSpawnLocation;
		for (const FFormationUnitData& FormationUnit : Formation.FormationUnits)
		{
			if (not FormationUnit.Unit.IsValid())
			{
				continue;
			}

			ICommands* Commands = FormationUnit.Unit.Get();
			if (not Commands)
			{
				continue;
			}

			if (Commands->GetIsSquadUnit())
			{
				const ECommandQueueError CommandError = Commands->RetreatToLocation(RetreatLocation, true);
				if (CommandError == ECommandQueueError::NoError)
				{
					FRetreatElement RetreatElement;
					RetreatElement.Unit = FormationUnit.Unit;
					RetreatElement.RetreatLocation = RetreatLocation;
					RetreatingSquadControllers.Add(RetreatElement);
					bHasIssuedRetreatOrderForFormation = true;
				}
				continue;
			}

			const ECommandQueueError CommandError = Commands->ReverseUnitToLocation(RetreatLocation, true);
			if (CommandError == ECommandQueueError::NoError)
			{
				FRetreatElement RetreatElement;
				RetreatElement.Unit = FormationUnit.Unit;
				RetreatElement.RetreatLocation = RetreatLocation;
				ReverseRetreatUnits.Add(RetreatElement);
				bHasIssuedRetreatOrderForFormation = true;
			}
		}

		if (bHasIssuedRetreatOrderForFormation)
		{
			FormationIDsToRemoveAfterRetreat.Add(Formation.FormationID);
		}
	}

	if (RetreatingSquadControllers.IsEmpty() && ReverseRetreatUnits.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"No valid retreat units found to track. \nAt AEnemyController::RetreatAllFormations()");
		return;
	}

	M_FormationController->RemoveActiveFormationsByID(FormationIDsToRemoveAfterRetreat);

	M_EnemyRetreatController->StartRetreat(
		RetreatingSquadControllers,
		ReverseRetreatUnits,
		CounterattackLocation,
		PostRetreatCounterStrategy,
		TileTillCounterAttackAfterLastRetreatingUnitReached,
		MaxTimeWaitTillCounterAttack);
}

bool AEnemyController::RetreatUnitToRallyPoint(AActor* UnitActor, const FVector& RallyLocation)
{
	if (not GetIsValidFormationController() || not GetIsValidEnemyRetreatController())
	{
		return false;
	}
	ICommands* Commands = Cast<ICommands>(UnitActor);
	if (not Commands)
	{
		return false;
	}

	// The formation would keep ordering the unit back to its waypoints.
	TArray<ASquadController*> SquadControllers;
	TArray<ATankMaster*> TankMasters;
	if (ASquadController* SquadController = Cast<ASquadController>(UnitActor))
	{
		SquadControllers.Add(SquadController);
	}
	else if (ATankMaster* TankMaster = Cast<ATankMaster>(UnitActor))
	{
		TankMasters.Add(TankMaster);
	}
	M_FormationController->RemoveUnitsFromAnyFormation(SquadControllers, TankMasters);

	bool bWasProjected = false;
	const FVector ProjectedRally = RTSFunctionLibrary::GetLocationProjected(this, RallyLocation, true, bWasProjected);
	const FVector RetreatLocation = bWasProjected ? ProjectedRally : RallyLocation;

	FRetreatElement RetreatElement;
	RetreatElement.Unit = TWeakInterfacePtr<ICommands>(Commands);
	RetreatElement.RetreatLocation = RetreatLocation;
	// A run across the map would need a path past the navmesh search limit and fail: go in legs; the last point of
	// the legged route is the retreat location itself.
	constexpr float NoStagingBeforeRally = 0.f;
	TArray<FVector> Route = FEnemyAttackRoute::BuildLeggedRoute(this, UnitActor->GetActorLocation(), RetreatLocation,
	                                                            EnemyAttackRouteConstants::DefaultMaxLegLength,
	                                                            NoStagingBeforeRally);
	Route.Pop();
	RetreatElement.RouteLegs = Route;

	const bool bIsSquad = Commands->GetIsSquadUnit();
	const FVector FirstTarget = RetreatElement.GetCurrentTarget();
	const ECommandQueueError CommandError = bIsSquad
		                                        ? Commands->RetreatToLocation(FirstTarget, true)
		                                        : Commands->ReverseUnitToLocation(FirstTarget, true);
	if (CommandError != ECommandQueueError::NoError)
	{
		return false;
	}
	const TArray<FRetreatElement> SquadElements = bIsSquad ? TArray<FRetreatElement>{RetreatElement} : TArray<FRetreatElement>{};
	const TArray<FRetreatElement> ReverseElements = bIsSquad ? TArray<FRetreatElement>{} : TArray<FRetreatElement>{RetreatElement};
	// RemoveUnits: the unit disappears at the rally point; the counterattack timers are never used.
	constexpr float NoCounterattackDelaySeconds = 0.f;
	constexpr float NoCounterattackTimeoutSeconds = 0.f;
	M_EnemyRetreatController->StartRetreat(
		SquadElements,
		ReverseElements,
		RetreatLocation,
		EPostRetreatCounterStrategy::RemoveUnits,
		NoCounterattackDelaySeconds,
		NoCounterattackTimeoutSeconds);
	return true;
}

int32 AEnemyController::ConvergePatrolFormationsOnLocation(
	const TArray<AActor*>& Units,
	const FVector& ConvergeLocation,
	const float CombatSecondsBeforeReturn,
	const float CombatCheckDelaySeconds)
{
	if (not GetIsValidFormationController())
	{
		return 0;
	}
	return M_FormationController->ConvergePatrolFormationsOnLocation(Units, ConvergeLocation,
	                                                                 CombatSecondsBeforeReturn,
	                                                                 CombatCheckDelaySeconds);
}

int32 AEnemyController::SendUnitsToAttackLocation(
	const TArray<AActor*>& Units,
	const FVector& TargetLocation,
	const FAttackMoveWaveSettings& AttackMoveSettings,
	const int32 MaxFormationWidth,
	const float FormationOffsetMlt,
	const TArray<FVector>& LeadInWaypoints)
{
	if (not GetIsValidFormationController())
	{
		return 0;
	}
	TArray<ASquadController*> SquadControllers;
	TArray<ATankMaster*> TankMasters;
	TArray<AActor*> SentUnits;
	FVector LocationSum = FVector::ZeroVector;
	for (AActor* Unit : Units)
	{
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
		SentUnits.Add(Unit);
		LocationSum += Unit->GetActorLocation();
	}
	if (SentUnits.IsEmpty())
	{
		return 0;
	}
	// Out of their patrol formation and the idle pool, so neither orders them back.
	M_FormationController->RemoveUnitsFromAnyFormation(SquadControllers, TankMasters);
	if (UEnemyDirectControlComponent* DirectControl = GetEnemyDirectControlComponent())
	{
		DirectControl->DeregisterDirectControlUnits(SentUnits);
	}
	const FVector GroupLocation = LocationSum / SentUnits.Num();
	TArray<FVector> Waypoints = LeadInWaypoints;
	const FVector LegStart = LeadInWaypoints.IsEmpty() ? GroupLocation : LeadInWaypoints.Last();
	Waypoints.Append(FEnemyAttackRoute::BuildLeggedRoute(this, LegStart, TargetLocation));
	M_FormationController->MoveAttackMoveFormationToLocation(
		SquadControllers, TankMasters, Waypoints, FRotator::ZeroRotator, MaxFormationWidth, FormationOffsetMlt,
		AttackMoveSettings, GroupLocation);
	return SentUnits.Num();
}

void AEnemyController::AddToWaveSupply(const int32 AddSupply)
{
	M_Resources.WaveSupply += AddSupply;
}

UEnemyNavigationAIComponent* AEnemyController::GetEnemyNavigationAIComponent() const
{
	if (not GetIsValidEnemyNavigationAIComponent())
	{
		return nullptr;
	}

	return M_EnemyNavigationAIComponent;
}

UEnemyFormationController* AEnemyController::GetEnemyFormationController() const
{
	if (not GetIsValidFormationController())
	{
		return nullptr;
	}

	return M_FormationController;
}

UEnemyBaseTrenchComponent* AEnemyController::GetEnemyBaseTrenchComponent() const
{
	if (not GetIsValidEnemyBaseTrenchComponent())
	{
		return nullptr;
	}
	return M_EnemyBaseTrenchComponent;
}

bool AEnemyController::GetIsValidEnemyBaseTrenchComponent() const
{
	if (IsValid(M_EnemyBaseTrenchComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_EnemyBaseTrenchComponent",
		"GetIsValidEnemyBaseTrenchComponent",
		this);
	return false;
}

UEnemyStrategicAIComponent* AEnemyController::GetEnemyStrategicAIComponent() const
{
	if (not GetIsValidEnemyStrategicAIComponent())
	{
		return nullptr;
	}

	return M_EnemyStrategicAIComponent;
}

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
UEnemyWaveController* AEnemyController::ShippingTest_GetEnemyWaveController() const
{
	if (not GetIsValidWaveController())
	{
		return nullptr;
	}

	return M_WaveController;
}
#endif

void AEnemyController::StartStrategicAIThinkingFromMission()
{
	if (M_EnemyAIMissionSettings.StrategicAIThinkingStartCondition !=
		EEnemyStrategicAIThinkingStartCondition::StartAfterMissionTrigger)
	{
		return;
	}

	if (not GetIsValidEnemyStrategicAIComponent())
	{
		return;
	}

	M_EnemyStrategicAIComponent->StartStrategicAIThinkingTimer();
}

UEnemyFieldConstructionComponent* AEnemyController::GetEnemyFieldConstructionComponent() const
{
	return M_FieldConstructionComponent;
}

UEnemyDirectControlComponent* AEnemyController::GetEnemyDirectControlComponent() const
{
	if (not GetIsValidEnemyDirectControlComponent())
	{
		return nullptr;
	}

	return M_EnemyDirectControlComponent;
}

UEnemyRetreatController* AEnemyController::GetEnemyRetreatController() const
{
	if (not GetIsValidEnemyRetreatController())
	{
		return nullptr;
	}

	return M_EnemyRetreatController;
}

UEnemyUnitAbilityAIComponent* AEnemyController::GetEnemyUnitAbilityAIComponent() const
{
	if (not GetIsValidEnemyUnitAbilityAIComponent())
	{
		return nullptr;
	}

	return M_EnemyUnitAbilityAIComponent;
}

void AEnemyController::AddTrainingComponentToAIBlackboard(UTrainerComponent* EnemyTrainer) const
{
	if(not IsValid(EnemyTrainer))
	{
		RTSFunctionLibrary::ReportError("Enemy trainer component provided for blackboard is not valid!");
		return;
	}
	if (not EnemyTrainer->GetTrainerSettings().bIsEnemyTrainer)
	{
		RTSFunctionLibrary::ReportError("Provided trainer component for blackboard is not set up as enemy trainer!");
		return;
	}
	if (not GetCanControlUnit(EnemyTrainer->GetOwner()))
	{
		// The blackboard's trainers are where this controller spawns the units it trains.
		RTSFunctionLibrary::ReportError(
			"Enemy trainer " + EnemyTrainer->GetName() + " belongs to another AI player than player " +
			FString::FromInt(ControlledPlayer) + "; it is not added to this controller's blackboard.");
		return;
	}
	UEnemyStrategicAIComponent* const StrategicAIComponent = GetEnemyStrategicAIComponent();
	if (not IsValid(StrategicAIComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Could not add enemy trainer component to blackboard because strategic AI component was invalid.");
		return;
	}
	FStrategicAIBlackboard& StrategicAIBlackboard = StrategicAIComponent->GetEditableStrategicAIBlackboard();
	StrategicAIBlackboard.TrainerComponents.AddUnique(EnemyTrainer);
}

void AEnemyController::BeginPlay()
{
	Super::BeginPlay();
	if (FRTSNetRole::GetIsConnectedClient(*this)
		|| (FRTSPlayers::HasMatchRoles() && not FRTSPlayers::IsValidAIPlayer(ControlledPlayer)))
	{
		return;
	}
	// Each enemy sub-component re-binds its owning-controller reference to GetOwner() in its own BeginPlay
	// (run during Super::BeginPlay above), so by this point they all point at this live controller rather
	// than the class default object. The strategic component and decision tree are bound at runtime below.
	CacheGenerationSeedFromGameInstance();
	BeginPlay_MoveAISettingsToStrategicAIBlackboard();
	// Only switches it on: survival sets it itself and must not be turned off here.
	if (M_EnemyAIMissionSettings.bUnitsAttackMoveBetweenWaypoints && GetIsValidFormationController())
	{
		M_FormationController->SetUseUnitAttackMoveOrders(true);
	}
	BeginPlay_InitStochasticDecisionTree();
	BeginPlay_InitEnemyGlobalAbilities();
	if (M_EnemyStrategicAIComponent)
	{
		M_EnemyStrategicAIComponent->InitStrategicAIComponent(this, M_StochasticDecisionTree);
	}
	
}

void AEnemyController::BeginPlay_InitEnemyGlobalAbilities()
{
	if (not GetIsValidEnemyGlobalAbilitiesManager())
	{
		return;
	}

	TArray<EGlobalAbility> AbilityTypes;
	AbilityTypes.Reserve(M_EnemyGlobalAbilityLoadout.Num());
	for (const FEnemyGlobalAbilityLoadoutEntry& LoadoutEntry : M_EnemyGlobalAbilityLoadout)
	{
		if (LoadoutEntry.AbilityType != EGlobalAbility::GA_None)
		{
			AbilityTypes.Add(LoadoutEntry.AbilityType);
		}
	}

	FVector StartPositionForAbilities = OverrideEnemyStartPosition.IsNearlyZero() ?  GetActorLocation() : OverrideEnemyStartPosition;
	UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	M_EnemyGlobalAbilitiesManager->InitGlobalAbilitiesManager(
		ControlledPlayer,
		AbilityTypes,
		nullptr,
		nullptr,
		GameUnitManager,
		nullptr,
		StartPositionForAbilities,
		EnemyAircraftHeight);

	for (const FEnemyGlobalAbilityLoadoutEntry& LoadoutEntry : M_EnemyGlobalAbilityLoadout)
	{
		UGlobalAbility* Ability = M_EnemyGlobalAbilitiesManager->FindLoadedAbilityByType(LoadoutEntry.AbilityType);
		M_EnemyGlobalAbilitiesManager->ApplyCooldownOverride(Ability, LoadoutEntry);
	}
}

void AEnemyController::SetEnemyGlobalAbilityLoadout(const TArray<FEnemyGlobalAbilityLoadoutEntry>& Loadout)
{
	M_EnemyGlobalAbilityLoadout = Loadout;
	BeginPlay_InitEnemyGlobalAbilities();
}

void AEnemyController::PostInitializeComponents_ValidateControlledPlayer()
{
	if (FRTSPlayers::HasMatchRoles())
	{
		ControlledPlayer = FRTSPlayers::AuthoredAIPlayer(ControlledPlayer);
		return;
	}
	if (FRTSPlayers::IsValidAIPlayer(ControlledPlayer))
	{
		return;
	}
	RTSFunctionLibrary::ReportError(
		"Enemy controller " + GetName() + " has ControlledPlayer " + FString::FromInt(ControlledPlayer) +
		", which is no AI player (2-4). It plays player " + FString::FromInt(RTSPlayers::FirstAIPlayer) +
		" instead.");
	ControlledPlayer = RTSPlayers::FirstAIPlayer;
}

void AEnemyController::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PostInitializeComponents_ValidateControlledPlayer();
	if (not FRTSPlayers::IsValidAIPlayer(ControlledPlayer))
	{
		return;
	}

	// Register this controller with the world subsystem
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	UEnemyControllerSubsystem* Subsystem = World->GetSubsystem<UEnemyControllerSubsystem>();
	if (not IsValid(Subsystem))
	{
		RTSFunctionLibrary::ReportError(TEXT("Could not find EnemyControllerSubsystem to register controller."));
		return;
	}

	Subsystem->SetEnemyController(this);
}

void AEnemyController::BeginPlay_InitStochasticDecisionTree()
{
	if(not IsValid(M_StochasticDecisionTree))
	{
		RTSFunctionLibrary::ReportError("No stochastic decision tree was added to the enemy contorller!");
		return;
	}
	M_StochasticDecisionTree->InitStochasticDecisionTree(M_EnemyStrategicAIComponent,
	                                                     M_EnemyDirectControlComponent,
	                                                     M_EnemyNavigationAIComponent,
	                                                     M_FormationController,
	                                                     this);
}

void AEnemyController::BeginPlay_MoveAISettingsToStrategicAIBlackboard() const
{
	UEnemyStrategicAIComponent* const StrategicAIComponent = GetEnemyStrategicAIComponent();
	if (not IsValid(StrategicAIComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Could not move AI settings to strategic AI blackboard because strategic AI component was invalid.");
		return;
	}

	FStrategicAIBlackboard& StrategicAIBlackboard = StrategicAIComponent->GetEditableStrategicAIBlackboard();
	StrategicAIBlackboard.StrategicAIMissionSettings = M_EnemyAIMissionSettings;
	// The settings regarding which units are unlocked at which tech level for this map.
	// Also contains training points per minute the enemy gets as well as the starting training points.
	FEnemyStrategicTrainingState& TrainingState = StrategicAIComponent->GetEditableEnemyTrainingState();
	TrainingState.EnemyLevelTraining  = M_EnemyLevelTraining;
	TrainingState.TrainingPoints = M_EnemyLevelTraining.TrainingPointsStart;
	
}

bool AEnemyController::GetIsValidFormationController() const
{
	if (not IsValid(M_FormationController))
	{
		RTSFunctionLibrary::ReportError("Invalid formation controller on enemy controller!");
		return false;
	}
	return true;
}

bool AEnemyController::GetIsValidWaveController() const
{
	if (not IsValid(M_WaveController))
	{
		RTSFunctionLibrary::ReportError("Invalid wave controller for enemy controller!");
		return false;
	}
	return true;
}

bool AEnemyController::GetIsValidFieldConstructionComponent() const
{
	if (not IsValid(M_FieldConstructionComponent))
	{
		RTSFunctionLibrary::ReportError("Invalid field construction component for enemy controller!");
		return false;
	}
	return true;
}

bool AEnemyController::GetIsValidEnemyNavigationAIComponent() const
{
	if (not IsValid(M_EnemyNavigationAIComponent))
	{
		RTSFunctionLibrary::ReportError("Invalid enemy navigation AI component for enemy controller!");
		return false;
	}
	return true;
}

bool AEnemyController::GetIsValidEnemyStrategicAIComponent() const
{
	if (not IsValid(M_EnemyStrategicAIComponent))
	{
		RTSFunctionLibrary::ReportError("Invalid enemy strategic AI component for enemy controller!");
		return false;
	}
	return true;
}

bool AEnemyController::GetIsValidEnemyRetreatController() const
{
	if (not IsValid(M_EnemyRetreatController))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_EnemyRetreatController",
			"AEnemyController::GetIsValidEnemyRetreatController",
			this);
		return false;
	}
	return true;
}

bool AEnemyController::GetIsValidEnemyUnitAbilityAIComponent() const
{
	if (not IsValid(M_EnemyUnitAbilityAIComponent))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_EnemyUnitAbilityAIComponent",
			"AEnemyController::GetIsValidEnemyUnitAbilityAIComponent",
			this);
		return false;
	}
	return true;
}

bool AEnemyController::GetIsValidEnemyDirectControlComponent() const
{
	if (not IsValid(M_EnemyDirectControlComponent))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_EnemyDirectControlComponent",
			"AEnemyController::GetIsValidEnemyDirectControlComponent",
			this);
		return false;
	}

	return true;
}

void AEnemyController::CacheGenerationSeedFromGameInstance()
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
		RTSFunctionLibrary::ReportError("Enemy controller could not cache generation seed from game instance.");
		return;
	}

	const FCampaignGenerationSettings CampaignGenerationSettings = RTSGameInstance->GetCampaignGenerationSettings();
	M_CachedGenerationSeed = CampaignGenerationSettings.GenerationSeed;
}

int32 AEnemyController::GetSeededIndex(const int32 OptionCount, const int32 DecisionSalt) const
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

float AEnemyController::GetSeededFloatInRange(const float MinValue, const float MaxValue,
                                              const int32 DecisionSalt) const
{
	const uint32 CombinedSeed = static_cast<uint32>(M_CachedGenerationSeed)
		+ static_cast<uint32>(DecisionSalt)
		+ static_cast<uint32>(M_SeedDecisionCounter);
	FRandomStream SeededRandomStream(static_cast<int32>(CombinedSeed));
	++M_SeedDecisionCounter;
	return SeededRandomStream.FRandRange(MinValue, MaxValue);
}

bool AEnemyController::TryGetSeededTrainingOption(
	const FAttackWaveElement& WaveElement,
	FTrainingOption& OutTrainingOption) const
{
	if (WaveElement.UnitOptions.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Field construction wave element has no unit options.");
		return false;
	}

	const int32 SeededIndex = GetSeededIndex(WaveElement.UnitOptions.Num(), 173);
	if (not WaveElement.UnitOptions.IsValidIndex(SeededIndex))
	{
		RTSFunctionLibrary::ReportError(
			"Field construction wave element seeded index was invalid.");
		return false;
	}

	OutTrainingOption = WaveElement.UnitOptions[SeededIndex];
	return true;
}

TArray<AActor*> AEnemyController::GetAllFormationActorsByUnitType(const bool bGetSquadActors) const
{
	TArray<AActor*> ValidFormationActors;
	if (not GetIsValidFormationController())
	{
		return ValidFormationActors;
	}

	TArray<FFormationData> ActiveFormations;
	M_FormationController->GetActiveFormationData(ActiveFormations);

	for (const FFormationData& FormationData : ActiveFormations)
	{
		for (const FFormationUnitData& FormationUnitData : FormationData.FormationUnits)
		{
			if (not FormationUnitData.Unit.IsValid())
			{
				continue;
			}

			ICommands* Commands = FormationUnitData.Unit.Get();
			if (not Commands)
			{
				continue;
			}

			const bool bIsSquadUnit = Commands->GetIsSquadUnit();
			if (bIsSquadUnit != bGetSquadActors)
			{
				continue;
			}

			AActor* OwnerActor = Commands->GetOwnerActor();
			if (not RTSFunctionLibrary::RTSIsValid(OwnerActor))
			{
				continue;
			}

			ValidFormationActors.Add(OwnerActor);
		}
	}

	return ValidFormationActors;
}

UGlobalAbilitiesManager* AEnemyController::GetEnemyGlobalAbilitiesManager() const
{
	if (not GetIsValidEnemyGlobalAbilitiesManager())
	{
		return nullptr;
	}

	return M_EnemyGlobalAbilitiesManager;
}

const FEnemyGlobalAbilityAISettings& AEnemyController::GetEnemyGlobalAbilityAISettings() const
{
	return M_EnemyGlobalAbilityAISettings;
}

bool AEnemyController::GetIsValidEnemyGlobalAbilitiesManager() const
{
	if (IsValid(M_EnemyGlobalAbilitiesManager))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		TEXT("M_EnemyGlobalAbilitiesManager"),
		TEXT("AEnemyController::GetIsValidEnemyGlobalAbilitiesManager"),
		this);
	return false;
}

void AEnemyController::CopyStrategicDecisionTreeFrom(const UStochasticDecisionTree* Template)
{
	if (not IsValid(Template))
	{
		RTSFunctionLibrary::ReportError("CopyStrategicDecisionTreeFrom called without a template tree.");
		return;
	}
	Modify();
	UStochasticDecisionTree* NewTree = DuplicateObject<UStochasticDecisionTree>(Template, this);
	if (not IsValid(NewTree))
	{
		RTSFunctionLibrary::ReportError("Failed to copy the strategic decision tree template.");
		return;
	}
	M_StochasticDecisionTree = NewTree;
	MarkPackageDirty();
}

void AEnemyController::OverrideStrategicDecisionTree(const UStochasticDecisionTree* Template)
{
	if (not IsValid(Template))
	{
		RTSFunctionLibrary::ReportError("OverrideStrategicDecisionTree called without a template tree.");
		return;
	}
	UStochasticDecisionTree* NewTree = DuplicateObject<UStochasticDecisionTree>(Template, this);
	if (not IsValid(NewTree))
	{
		RTSFunctionLibrary::ReportError("Failed to duplicate the strategic decision tree template.");
		return;
	}
	M_StochasticDecisionTree = NewTree;
	BeginPlay_InitStochasticDecisionTree();
	if (GetIsValidEnemyStrategicAIComponent())
	{
		M_EnemyStrategicAIComponent->SetStochasticDecisionTree(M_StochasticDecisionTree);
	}
}
