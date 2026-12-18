// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/EnemyResources/EnemyResources.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFieldConstructionComponent/EnemyFieldConstructionComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyNavigationAIComponent/EnemyNavigationAIComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StochasticDecisionTree/StochasticDecisionTree.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyAITechLevel/EnemyAITechLevel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "EnemyController.generated.h"


class UTrainerComponent;
struct FTrainingOption;
struct FAttackWaveElement;
struct FAttackMoveWaveSettings;
struct FAttackWaveRequest;
enum class EEnemyWaveType : uint8;
enum class EPostRetreatCounterStrategy : uint8;
class UEnemyWaveController;
struct FEnemyResources;
class UEnemyFormationController;
class UEnemyRetreatController;
class UEnemyNavigationAIComponent;
class UEnemyStrategicAIComponent;
class UEnemyDirectControlComponent;
class UEnemyUnitAbilityAIComponent;
class UEnemyBaseTrenchComponent;
class ATankMaster;
class ASquadController;
class URTSGameInstance;

/**
 * @brief Coordinates enemy formations and wave orchestration for AI-controlled assaults.
 * Place one per AI player in a map and set ControlledPlayer: everything the controller spawns, counts and orders
 * belongs to that player. Find it with FRTS_Statics::GetEnemyControllerForPlayer.
 */
UCLASS()
class RTS_SURVIVAL_API AEnemyController : public AActorObjectsMaster
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	AEnemyController(const FObjectInitializer& ObjectInitializer);

	/** @return The AI player this controller plays (FirstAIPlayer..MaxPlayers). */
	UFUNCTION(BlueprintPure, Category = "Enemy Controller")
	int32 GetControlledPlayer() const;

	/**
	 * @brief Owner to hand to the async spawner for a unit this controller creates.
	 * @return INDEX_NONE for the first AI player, whose units keep the owner of their Blueprint as they always did;
	 * the controlled player for every other AI player.
	 */
	int32 GetSpawnOwnerOverride() const;

	/**
	 * @brief Whether this controller may take a unit under its command.
	 * @param Unit Squad controller, tank or other unit actor.
	 * @return False only for a unit of another AI player, which has a controller of its own. Human, neutral and
	 * unset owners are accepted, as they were when there was one controller.
	 */
	bool GetCanControlUnit(const AActor* Unit) const;

	/** Logs a unit this controller spawned that came up for another player (a Blueprint with a different owner). */
	void LogSpawnedUnitOwnerMismatch(const AActor* SpawnedUnit) const;

	UStochasticDecisionTree* GetStrategicDecisionTree();

	/**
	 * @brief Replaces the map-authored decision tree with a copy of Template, for game modes that share one tree
	 * across maps (survival). Call after BeginPlay; think timers keep running.
	 */
	void OverrideStrategicDecisionTree(const UStochasticDecisionTree* Template);

	/**
	 * @brief Editor setup for mission maps: gives this placed controller its own copy of an authored tree (for example
	 * DA_SurvivalWaveSettings' tree). Without a tree no training pressure builds, so the AI never trains.
	 * @param Template Tree to copy, with its instanced sub-actions; saved with the map.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Strategic AI|Brain")
	void CopyStrategicDecisionTreeFrom(const UStochasticDecisionTree* Template);
	UGlobalAbilitiesManager* GetGlobalAbilitiesManager();

	// This is used to evaluate whether the AI can use its decision tree to manually control units that are 'idle' on the blackboard
	// which makes them eligible for strategic AI commands that take direct control of units.
	// Use this function to turn it on or off at runtime, use the settings struct on the instance in the map (M_EnemyAIMissionSettings)
	// to set this on or off at the start of a mission.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetAllowDirectControlStochasticDecisionTree(const bool bAllow);

	/**
	 * @brief Mission training at runtime (e.g. per difficulty from a data asset): units, pace and cap replace the map's
	 * values in the running AI. The listed units become trainable at any standing barracks / vehicle building.
	 * @param Override The training to use from now on; the AI's points are set to its TrainingPointsStart.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Strategic AI|Training")
	void ApplyMissionTraining(const FEnemyMissionTrainingOverride& Override);

	// Assumes the wave supply was already paid for!
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void MoveFormationToLocation(
		const TArray<ASquadController*>& SquadControllers,
		const TArray<ATankMaster*>& TankMasters,
		const TArray<FVector>& Waypoints,
		const FRotator& FinalWaypointDirection,
		const int32 MaxFormationWidth = 2,
		const float FormationOffsetMlt = 1.f,
		const FVector& AverageSpawnLocation = FVector::ZeroVector);

	/**
	 * 
	 * @param WaveType Determines wave logic: depending on actor? Time depending on generator buildings?
	 * @param WaveElements Defines a unit type and spawn point.
	 * @param WaveInterval The interval between the wave elements spawning.
	 * @param IntervalVarianceFraction Variance factor in [0.0 - 1.0) interval that determines the variance of the wave interval.
	 * Set to zero for no variance.
	 * @param Waypoints The waypoints that the formation will move to.
	 * @param FinalWaypointDirection The final direction the formation will face when it reaches the last waypoint.
	 * @param MaxFormationWidth The maximum width of the formation that is spawned in units next to eachother.
	 * @param bInstantStart Whether to start instantly or wait for the first timer.
	 * @param WaveCreator The actor that spawns this wave needs to be RTS IsValid can be left empty depending on wave type.
	 * @param WaveTimerAffectingBuildings The generator buildings checked for validity that influence the wave spawn timing.
	 * @param PerAffectingBuildingTimerFraction in (0.0 - 1.0) interval that determines
	 * the fraction of the wave interval that is added for each building generator that is destroyed.
	 * @param FormationOffsetMultiplier Multiplier for the formation offset when spawning units in formation.
	 * @note Possibly Leave WaveCreator and WaveTimerAffectingBuildings empty if the wave type does not depend on them.
	 * @note The wave handles wave supply logic; if a wave cannot spawn due to supply issues it will wait till the next wave iteration.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void CreateAttackWave(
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
		const float PerAffectingBuildingTimerFraction = 0.f,
		const float FormationOffsetMultiplier = 1.f);

	/**
	 * @brief Creates a one-off enemy attack wave with an optional delay before spawning.
	 * @param WaveType Determines wave logic and whether an owning actor is required.
	 * @param WaveElements Defines a unit type and spawn point.
	 * @param Waypoints The waypoints that the formation will move to.
	 * @param FinalWaypointDirection The final direction the formation will face when it reaches the last waypoint.
	 * @param MaxFormationWidth The maximum width of the formation that is spawned in units next to eachother.
	 * @param TimeTillWave Delay before starting the wave; zero or less starts immediately.
	 * @param WaveCreator The actor that spawns this wave needs to be RTS IsValid can be left empty depending on wave type.
	 * @param FormationOffsetMultiplier Multiplier for the formation offset when spawning units in formation.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void CreateSingleAttackWave(
		const EEnemyWaveType WaveType,
		const TArray<FAttackWaveElement>& WaveElements,
		const TArray<FVector>& Waypoints,
		const FRotator& FinalWaypointDirection,
		const int32 MaxFormationWidth = 2,
		const float TimeTillWave = 0.f,
		AActor* WaveCreator = nullptr,
		const float FormationOffsetMultiplier = 1.f);

	/**
	 * @brief Use when a wave should support allies in combat before advancing to the next waypoint.
	 * @param WaveType Determines wave logic: depending on actor? Time depending on generator buildings?
	 * @param WaveElements Defines a unit type and spawn point.
	 * @param WaveInterval The interval between the wave elements spawning.
	 * @param IntervalVarianceFraction Randomizes each spawn delay around WaveInterval.
	 *        Actual delay is WaveInterval +/- (WaveInterval * IntervalVarianceFraction).
	 *        Example: 0.25 => delays vary from 75% to 125% of WaveInterval. Use 0 to disable variance.
	 * @param Waypoints The waypoints that the formation will move to.
	 * @param FinalWaypointDirection The final direction the formation will face when it reaches the last waypoint.
	 * @param MaxFormationWidth The maximum width of the formation that is spawned in units next to each other.
	 * @param bInstantStart Whether to start instantly or wait for the first timer.
	 * @param WaveCreator The actor that spawns this wave needs to be RTS IsValid can be left empty depending on wave type.
	 * @param WaveTimerAffectingBuildings Optional: “generator” buildings that slow the wave cadence when destroyed/invalid.
	 *        Each time the next spawn delay is computed, every affecting building that is missing/invalid contributes an
	 *        additional PerAffectingBuildingTimerFraction * WaveInterval to that delay. Leave empty to ignore buildings.
	 * @param PerAffectingBuildingTimerFraction Extra delay per destroyed/invalid affecting building, expressed as a fraction
	 *        of WaveInterval (e.g. 0.10 adds +10% of WaveInterval per building; 3 destroyed => +30% of WaveInterval).
	 * @param FormationOffsetMultiplier Multiplier for the formation offset when spawning units in formation.
	 * @param HelpOffsetRadiusMltMax When assisting an allied combat unit, helpers pick a random ring distance around that unit:
	 *        Distance = (AllyFormationInnerRadius * RandomRange(HelpOffsetRadiusMltMin, HelpOffsetRadiusMltMax)).
	 *        Increasing this pushes helpers farther away (less clumping, more spacing).
	 * @param HelpOffsetRadiusMltMin See HelpOffsetRadiusMltMax; minimum multiplier for the random assist-ring distance.
	 *        Too low can cause helpers to stack/overlap near the ally and fail nav projections more often.
	 * @param MaxAttackTimeBeforeAdvancingToNextWayPoint Combat “linger” time at a waypoint.
	 *        <= 0: formation will NOT advance while any unit is in combat (holds the waypoint indefinitely).
	 *        > 0: once combat at this waypoint has lasted this many seconds, the formation is allowed to advance even if
	 *        fighting continues. Timer resets for a unit when it leaves combat.
	 * @param MaxTriesFindNavPointForHelpOffset How many random candidate assist positions to try per update (per idle helper).
	 *        Each try does a nav projection; higher values improve reliability but increase CPU cost when many units assist.
	 * @param ProjectionScale Nav projection extent scale used when projecting candidate help locations onto the navmesh.
	 *        Larger values make projections succeed more often on uneven terrain, but can “snap” through nearby obstacles
	 *        if set too high.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void CreateAttackMoveWave(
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
		const float PerAffectingBuildingTimerFraction = 0.1,
		const float FormationOffsetMultiplier = 1.f,
		const float HelpOffsetRadiusMltMax = 1.2,
		const float HelpOffsetRadiusMltMin = 1.0,
		const float MaxAttackTimeBeforeAdvancingToNextWayPoint = 0.f,
		const int32 MaxTriesFindNavPointForHelpOffset = 3,
		const float ProjectionScale = 1.f);

	/**
	 * @brief Use when a single wave should wait on combat and assist allies before moving on.
	 * @param WaveType Determines wave logic and whether an owning actor is required.
	 * @param WaveElements Defines a unit type and spawn point.
	 * @param Waypoints The waypoints that the formation will move to.
	 * @param FinalWaypointDirection The final direction the formation will face when it reaches the last waypoint.
	 * @param MaxFormationWidth The maximum width of the formation that is spawned in units next to each other.
	 * @param TimeTillWave Delay before starting the wave; zero or less starts immediately.
	 * @param WaveCreator The actor that spawns this wave needs to be RTS IsValid can be left empty depending on wave type.
	 * @param FormationOffsetMultiplier Multiplier for the formation offset when spawning units in formation.
	 * @param HelpOffsetRadiusMltMax When assisting an allied combat unit, helpers pick a random ring distance around that unit:
	 *        Distance = (AllyFormationInnerRadius * RandomRange(HelpOffsetRadiusMltMin, HelpOffsetRadiusMltMax)).
	 *        Increasing this pushes helpers farther away (less clumping, more spacing).
	 * @param HelpOffsetRadiusMltMin See HelpOffsetRadiusMltMax; minimum multiplier for the random assist-ring distance.
	 *        Too low can cause helpers to stack/overlap near the ally and fail nav projections more often.
	 * @param MaxAttackTimeBeforeAdvancingToNextWayPoint Combat “linger” time at a waypoint.
	 *        <= 0: formation will NOT advance while any unit is in combat (holds the waypoint indefinitely).
	 *        > 0: once combat at this waypoint has lasted this many seconds, the formation is allowed to advance even if
	 *        fighting continues. Timer resets for a unit when it leaves combat.
	 * @param MaxTriesFindNavPointForHelpOffset How many random candidate assist positions to try per update (per idle helper).
	 *        Each try does a nav projection; higher values improve reliability but increase CPU cost when many units assist.
	 * @param ProjectionScale Nav projection extent scale used when projecting candidate help locations onto the navmesh.
	 *        Larger values make projections succeed more often on uneven terrain, but can “snap” through nearby obstacles
	 *        if set too high.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void CreateSingleAttackMoveWave(
		const EEnemyWaveType WaveType,
		const TArray<FAttackWaveElement>& WaveElements,
		const TArray<FVector>& Waypoints,
		const FRotator& FinalWaypointDirection,
		const int32 MaxFormationWidth = 2,
		const float TimeTillWave = 0.f,
		AActor* WaveCreator = nullptr,
		const float FormationOffsetMultiplier = 1.f,
		const float HelpOffsetRadiusMltMax = 1.2,
		const float HelpOffsetRadiusMltMin = 1.0,
		const float MaxAttackTimeBeforeAdvancingToNextWayPoint = 0.f,
		const int32 MaxTriesFindNavPointForHelpOffset = 3,
		const float ProjectionScale = 1.f);

	/**
	 * @brief Spawns one patrol group that cycles random patrol points while using attack-move support logic in combat.
	 * @param SpawnLocations Spawn positions for each patrol unit that should be created.
	 * @param TrainingOptions Unit options shared by every spawn location.
	 * @param PatrolPoints Patrol points picked at random after each completed guard cycle.
	 * @param OverrideFirstPatrolPointIndex Optional patrol point index used for the first patrol destination.
	 * @param AmountIterationsAtPatrolPoint Number of guard iterations executed per reached patrol point.
	 * @param GuardTimePerPatrolPointIteration Delay between guard iterations.
	 * @param GuardSphereRadius Radius used to pick guard offsets around the active patrol point.
	 * @param MaxFormationWidth Maximum row width used by the spawned patrol formation.
	 * @param TimeTillPatrol Delay before this single patrol wave starts.
	 * @param FormationOffsetMultiplier Multiplier for unit offsets in the formation.
	 * @param HelpOffsetRadiusMltMax Max help offset multiplier used for attack-move assistance.
	 * @param HelpOffsetRadiusMltMin Min help offset multiplier used for attack-move assistance.
	 * @param MaxAttackTimeBeforeAdvancingToNextWayPoint Max combat linger time before the patrol may continue.
	 * @param MaxTriesFindNavPointForHelpOffset Number of nav projection attempts for support positions.
	 * @param ProjectionScale Projection scale used for nav projection checks.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void CreateSingleRandomPatrolWithAttackMoveWave(
		const TArray<FVector>& SpawnLocations,
		const TArray<FTrainingOption>& TrainingOptions,
		const TArray<FVector>& PatrolPoints,
		const int32 OverrideFirstPatrolPointIndex,
		const int32 AmountIterationsAtPatrolPoint,
		const float GuardTimePerPatrolPointIteration,
		const float GuardSphereRadius,
		const int32 MaxFormationWidth = 2,
		const float TimeTillPatrol = 0.f,
		const float FormationOffsetMultiplier = 1.f,
		const float HelpOffsetRadiusMltMax = 1.2f,
		const float HelpOffsetRadiusMltMin = 1.0f,
		const float MaxAttackTimeBeforeAdvancingToNextWayPoint = 0.f,
		const int32 MaxTriesFindNavPointForHelpOffset = 3,
		const float ProjectionScale = 1.f);


	/**
	 * @brief Starts a wave configured entirely by data (placed AEnemyWaveSpawner actors) on this controller's wave
	 * controller, so it shares wave supply, owning-building checks, formations and the direct-control handoff.
	 * @param Request Units, movement kind, iteration count, owning building and callbacks of the wave.
	 * @return The wave ID, or INDEX_NONE when the request is invalid or the wave controller is missing.
	 */
	int32 StartWaveFromRequest(const FAttackWaveRequest& Request);

	/** @brief Stops a wave started with StartWaveFromRequest; units it already spawned keep their orders. */
	void StopWave(const int32 WaveID);

	/**
	 * @brief Assigns squads to construct field constructions at provided locations.
	 * @param SquadControllers Squads used to determine available field constructions.
	 * @param ConstructionLocations Locations to build at.
	 * @param AdditionalLocationsStrategy Strategy to fetch more locations when the order runs out.
	 * @param Strategy Desired strategy or None to pick one automatically.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void CreateFieldConstructionOrder(
		const TArray<ASquadController*>& SquadControllers,
		const TArray<FVector>& ConstructionLocations,
		const FFindAddtionalLocationsStrategy& AdditionalLocationsStrategy,
		const EFieldConstructionStrategy Strategy = EFieldConstructionStrategy::None);

	/**
	 * @brief Spawns squads for wave elements and issues a construction order once all spawns complete.
	 * @param WaveElements Units to spawn and their spawn locations.
	 * @param ConstructionLocations Locations to build at.
	 * @param AdditionalLocationsStrategy Strategy to fetch more locations when the order runs out.
	 * @param Strategy Desired strategy or None to pick automatically.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void CreateFieldConstructionOrderFromWaveElements(
		const TArray<FAttackWaveElement>& WaveElements,
		const TArray<FVector>& ConstructionLocations,
		const FFindAddtionalLocationsStrategy& AdditionalLocationsStrategy,
		const EFieldConstructionStrategy Strategy = EFieldConstructionStrategy::None);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetFieldConstructionOrderInterval(const float NewIntervalSeconds);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Enemy|Formation")
	TArray<AActor*> GetAllTankActorsInFormations() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Enemy|Formation")
	TArray<AActor*> GetAllSquadControllerActorsInFormations() const;


	void DebugAllActiveFormations() const;

	/**
	 * @brief Use when formations must pause to support allied combat before resuming movement.
	 * @param SquadControllers Squads to move in formation.
	 * @param TankMasters Tanks to move in formation.
	 * @param Waypoints Formation movement path.
	 * @param FinalWaypointDirection Direction the formation should face at the final waypoint.
	 * @param MaxFormationWidth Maximum number of units in a row.
	 * @param FormationOffsetMlt Multiplier applied to formation offsets.
	 * @param AttackMoveSettings Settings that control help offset logic and combat waiting.
	 */
	void MoveAttackMoveFormationToLocation(
		const TArray<ASquadController*>& SquadControllers,
		const TArray<ATankMaster*>& TankMasters,
		const TArray<FVector>& Waypoints,
		const FRotator& FinalWaypointDirection,
		const int32 MaxFormationWidth,
		const float FormationOffsetMlt,
		const FAttackMoveWaveSettings& AttackMoveSettings,
		const FVector& AverageSpawnLocation = FVector::ZeroVector);

	/**
	 * @brief Starts movement logic for a formation that patrols random points and pauses to support combat.
	 * @param SquadControllers Squads included in the patrol formation.
	 * @param TankMasters Tanks included in the patrol formation.
	 * @param PatrolPoints Patrol points the formation can visit.
	 * @param OverrideFirstPatrolPointIndex Optional first patrol point index override.
	 * @param AmountIterationsAtPatrolPoint Number of guard iterations per patrol point.
	 * @param GuardTimePerPatrolPointIteration Delay between guard iterations.
	 * @param GuardSphereRadius Radius used when sampling guard points around the patrol point.
	 * @param MaxFormationWidth Maximum row width for offsets.
	 * @param FormationOffsetMlt Formation offset multiplier.
	 * @param AttackMoveSettings Shared attack-move assist and combat wait settings.
	 * @param AverageSpawnLocation Average spawn location used for formation context.
	 */
	void MoveRandomPatrolWithAttackMoveFormation(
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
		const FVector& AverageSpawnLocation = FVector::ZeroVector);

	/**
	 * @brief Orders all active formations to retreat so the AI can regroup before counterattacking.
	 * @param CounterattackLocation Location used when regrouping units should re-engage.
	 * @param PostRetreatCounterStrategy Determines what happens after all units reach retreat.
	 * @param TileTillCounterAttackAfterLastRetreatingUnitReached Delay after the last unit reaches retreat.
	 * @param MaxTimeWaitTillCounterAttack Hard timeout before forcing a counterattack.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RetreatAllFormations(
		const FVector& CounterattackLocation,
		const EPostRetreatCounterStrategy PostRetreatCounterStrategy,
		const float TileTillCounterAttackAfterLastRetreatingUnitReached = 60.f,
		const float MaxTimeWaitTillCounterAttack = 120.f);

	/**
	 * @brief Pulls one unit out of its formation and sends it to a rally point, e.g. a beaten squad falling back to
	 * its base. The retreat controller tracks it and removes it on arrival, as if it went inside.
	 * @param UnitActor A squad controller or vehicle of this enemy.
	 * @param RallyLocation Where it runs to; projected onto the navmesh when possible.
	 * @return True when the order was issued and the retreat controller tracks the unit.
	 */
	bool RetreatUnitToRallyPoint(AActor* UnitActor, const FVector& RallyLocation);

	/**
	 * @brief Answers an alarm with patrols: the random patrol formations holding these units attack-move to the
	 * location, then return to their patrol loop (UEnemyFormationController::ConvergePatrolFormationsOnLocation).
	 * @param Units Squad controllers and vehicles of this enemy.
	 * @param ConvergeLocation Where the formations attack-move to.
	 * @param CombatSecondsBeforeReturn Seconds after a formation first fights before it breaks off and returns.
	 * @param CombatCheckDelaySeconds Seconds after the order before combat or arrival can start the return.
	 * @return How many of Units are in a formation that was sent.
	 */
	int32 ConvergePatrolFormationsOnLocation(
		const TArray<AActor*>& Units,
		const FVector& ConvergeLocation,
		const float CombatSecondsBeforeReturn,
		const float CombatCheckDelaySeconds = 0.f);

	/**
	 * @brief Turns units of this enemy (patrols, garrisons, landed drops) into one attack-move group on a far target:
	 * they leave any formation and the AI's idle pool, then attack-move along a legged route (FEnemyAttackRoute) so no
	 * single move outruns the navmesh search limit. They do not return; at the target they join direct control.
	 * @param Units Squad controllers and vehicles of this enemy; dead ones are skipped.
	 * @param TargetLocation Where the group goes (the player HQ).
	 * @param AttackMoveSettings How the group helps its units in combat on the way.
	 * @param MaxFormationWidth Most units side by side.
	 * @param FormationOffsetMlt Spacing multiplier of the formation.
	 * @param LeadInWaypoints Fixed points walked first (the way out of a cramped base); the legs start at the last.
	 * @return Units sent; 0 when none was alive.
	 */
	int32 SendUnitsToAttackLocation(
		const TArray<AActor*>& Units,
		const FVector& TargetLocation,
		const FAttackMoveWaveSettings& AttackMoveSettings,
		const int32 MaxFormationWidth = 3,
		const float FormationOffsetMlt = 1.f,
		const TArray<FVector>& LeadInWaypoints = TArray<FVector>());

	// ------------------------------------------------------------
	// Enemy Resources Management
	// ------------------------------------------------------------
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	int32 GetEnemyWaveSupply() const
	{
		return M_Resources.WaveSupply;
	}

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetEnemyWaveSupply(const int32 NewSupply)
	{
		M_Resources.WaveSupply = NewSupply;
	}

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void AddToWaveSupply(const int32 AddSupply);

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable)
	UEnemyNavigationAIComponent* GetEnemyNavigationAIComponent() const;

	UEnemyFormationController* GetEnemyFormationController() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable)
	UEnemyStrategicAIComponent* GetEnemyStrategicAIComponent() const;

	/** @return How many free harvesters each of this AI's Soviet refineries keeps (USovietRefineryComponent). */
	int32 GetMaxHarvestersPerRefinery() const { return M_EnemyAIMissionSettings.MaxHarvestersPerRefinery; }

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable)
	UEnemyBaseTrenchComponent* GetEnemyBaseTrenchComponent() const;

	// Starts strategic thinking when this controller is configured to wait for a mission trigger.
	void StartStrategicAIThinkingFromMission();

	UGlobalAbilitiesManager* GetEnemyGlobalAbilitiesManager() const;
	const FEnemyGlobalAbilityAISettings& GetEnemyGlobalAbilityAISettings() const;

	/**
	 * @brief Replaces this AI's global abilities with the loadout and loads them now (cooldown overrides included).
	 * The skirmish AI draws its loadout once the match difficulty is known, after BeginPlay.
	 * @param Loadout The abilities to have from now on.
	 */
	void SetEnemyGlobalAbilityLoadout(const TArray<FEnemyGlobalAbilityLoadoutEntry>& Loadout);

	/**
	 * @brief Lets a kind of AI narrow, or add to, the ability and target pairs the strategic AI picks one of.
	 * The default keeps them all (missions).
	 * @param AvailableAbilities Loaded abilities that are off cooldown.
	 * @param InOutOptions Ability and target pairs.
	 */
	virtual void FilterEnemyGlobalAbilityOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
	                                             TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const
	{
	}

	/** @brief Called after the strategic AI sent a global ability. */
	virtual void OnEnemyGlobalAbilityExecuted(const UGlobalAbility& Ability, const FVector& TargetLocation)
	{
	}

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
	UEnemyWaveController* ShippingTest_GetEnemyWaveController() const;
	const TArray<FEnemyGlobalAbilityLoadoutEntry>& ShippingTest_GetEnemyGlobalAbilityLoadout() const
	{
		return M_EnemyGlobalAbilityLoadout;
	}
#endif


	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable)
	UEnemyFieldConstructionComponent* GetEnemyFieldConstructionComponent() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable)
	UEnemyDirectControlComponent* GetEnemyDirectControlComponent() const;

	UEnemyRetreatController* GetEnemyRetreatController() const;
	UEnemyUnitAbilityAIComponent* GetEnemyUnitAbilityAIComponent() const;

	void AddTrainingComponentToAIBlackboard(UTrainerComponent* EnemyTrainer) const;

	// ------------------------------------------------------------
	// END Enemy Resources Management
	// ------------------------------------------------------------

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	virtual void PostInitializeComponents() override;

	// The AI player this controller plays: 2, 3 or 4. A map holds at most one controller per player; a second one
	// for the same player is reported and ignored.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy Controller", meta = (ClampMin = "2", ClampMax = "4"))
	int32 ControlledPlayer = RTSPlayers::FirstAIPlayer;

	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Strategic AI|Brain",
		meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStochasticDecisionTree> M_StochasticDecisionTree = nullptr;

	// Settings for the strategic AI on this map.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strategic AI|Settings")
	FEnemyAIMissionSettings M_EnemyAIMissionSettings;
	// Holds the Tank and squad training options unlocked for a given tech level as well as the building types needed to unlock
	// that tech level.
	// Can be adjusted per map.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strategic AI|Settings")
	FEnemyLevelTraining M_EnemyLevelTraining;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Global Abilities")
	TArray<FEnemyGlobalAbilityLoadoutEntry> M_EnemyGlobalAbilityLoadout;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Global Abilities")
	float EnemyAircraftHeight = 2200;
	
	// If this is not set to a non-zero vector the global ability manager will use the enemy controller's location instead.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Global Abilities")
	FVector OverrideEnemyStartPosition = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Global Abilities")
	FEnemyGlobalAbilityAISettings M_EnemyGlobalAbilityAISettings;

private:
	void BeginPlay_InitStochasticDecisionTree();
	void BeginPlay_MoveAISettingsToStrategicAIBlackboard() const;
	void BeginPlay_InitEnemyGlobalAbilities();
	// Runs before the controller registers: a ControlledPlayer that is no AI player is reported and set to the first.
	void PostInitializeComponents_ValidateControlledPlayer();

	UPROPERTY()
	TObjectPtr<UEnemyFormationController> M_FormationController;

	UPROPERTY()
	TObjectPtr<UEnemyWaveController> M_WaveController;

	UPROPERTY()
	TObjectPtr<UEnemyFieldConstructionComponent> M_FieldConstructionComponent;

	UPROPERTY()
	TObjectPtr<UEnemyNavigationAIComponent> M_EnemyNavigationAIComponent;

	UPROPERTY()
	TObjectPtr<UEnemyStrategicAIComponent> M_EnemyStrategicAIComponent;

	UPROPERTY()
	TObjectPtr<UEnemyRetreatController> M_EnemyRetreatController;

	UPROPERTY()
	TObjectPtr<UEnemyDirectControlComponent> M_EnemyDirectControlComponent;

	// Lets enemy squads and tanks use their behaviour and grenade abilities; runs on its own timer.
	UPROPERTY()
	TObjectPtr<UEnemyUnitAbilityAIComponent> M_EnemyUnitAbilityAIComponent;

	UPROPERTY()
	TObjectPtr<UGlobalAbilitiesManager> M_EnemyGlobalAbilitiesManager;

	// Digs Soviet trenches out of the AI's pits and around its bases; its settings are edited per map here.
	UPROPERTY(VisibleAnywhere, Category = "Base Trenches")
	TObjectPtr<UEnemyBaseTrenchComponent> M_EnemyBaseTrenchComponent;

	TArray<TWeakObjectPtr<ATankMaster>> M_Tanks;
	TArray<TWeakObjectPtr<ASquadController>> M_Squads;

	bool GetIsValidFormationController() const;
	bool GetIsValidWaveController() const;
	bool GetIsValidFieldConstructionComponent() const;
	bool GetIsValidEnemyNavigationAIComponent() const;
	bool GetIsValidEnemyStrategicAIComponent() const;
	bool GetIsValidEnemyRetreatController() const;
	bool GetIsValidEnemyDirectControlComponent() const;
	bool GetIsValidEnemyUnitAbilityAIComponent() const;
	bool GetIsValidEnemyGlobalAbilitiesManager() const;
	bool GetIsValidEnemyBaseTrenchComponent() const;
	void CacheGenerationSeedFromGameInstance();
	int32 GetSeededIndex(const int32 OptionCount, const int32 DecisionSalt = 0) const;
	float GetSeededFloatInRange(const float MinValue, const float MaxValue, const int32 DecisionSalt = 0) const;
	bool TryGetSeededTrainingOption(
		const FAttackWaveElement& WaveElement,
		FTrainingOption& OutTrainingOption) const;
	TArray<AActor*> GetAllFormationActorsByUnitType(const bool bGetSquadActors) const;

	// Contains the supplies and other resource settings for waves and construction.
	FEnemyResources M_Resources;
	int32 M_CachedGenerationSeed = 0;
	mutable int32 M_SeedDecisionCounter = 0;
};
