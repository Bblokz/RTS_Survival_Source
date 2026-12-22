// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderMissionSubsystem.generated.h"

class AEnemyAirDrop;
class AEnemyWaveSpawner;
class AMissionManager;
class ARTSAsyncSpawner;
class UMissionBase;
class UWorldBuilderCatalog;
class UWorldBuilderObjectiveMission;
class UWorldBuilderTerrain;

/**
 * @brief Runs a custom mission map: puts the enemy forces of the map on the field, judges the objectives, and ends the
 * match when they are done, one is lost, or the player's headquarters falls. UWorldBuilderPlaySubsystem starts it on
 * mission maps.
 */
UCLASS()
class UWorldBuilderMissionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/**
	 * @brief Adds the enemy and the objectives; call before any actor begins play.
	 * @param Document The mission map.
	 * @param Terrain Its ground, already applied to the level.
	 */
	void StartMission(const TSharedRef<FWorldBuilderDocument>& Document, UWorldBuilderTerrain& Terrain);

	/**
	 * @brief The same for a co-op match, on the host and after both players arrived. The enemy stands at the third start
	 * and UWorldBuilderCoopDirector decides who wins, so no missions are added.
	 */
	void StartCoopMission(const TSharedRef<FWorldBuilderDocument>& Document, UWorldBuilderTerrain& Terrain);

	bool GetIsMissionRunning() const { return M_Document.IsValid(); }
	/** @return Whether the forces came without a single target of some objective, so the match cannot be won. */
	bool GetHasFailed() const { return bM_HasFailed; }
	/** @return FWorldBuilderObjectiveProgress::Left of each objective, in the order of the map; empty until they start. */
	TArray<int32> GetObjectivesLeft() const;
	/** @return Whether every force that stands on the map from the start has arrived and the objectives watch them. */
	bool GetHasStartedObjectives() const { return bM_HasStartedObjectives; }
	int32 GetCompletedObjectives() const;
	/** @return A bit for each trigger of the map that has happened, in the order of the map. */
	uint32 GetHappenedTriggers() const { return M_HappenedTriggers; }
	/** @return Squads and vehicles of a player in a region; a squad counts once for each soldier in it. */
	int32 CountUnitsIn(const FWorldBuilderPoint& Region, uint8 Player) const;
	/** @return The units of a group, or the building of an object, that are still in the level. */
	TArray<AActor*> GetActors(int32 Key) const;
	/** @return How many units of a group came into the level so far, dead or alive. */
	int32 CountArrived(int32 Key) const;

private:
	/** @return The enemy's player number; a co-op match keeps player 2 for the guest. */
	int32 GetEnemyPlayer() const;
	void StartForcesTimer();
	void SpawnEnemyController() const;
	/** The enemy with a base of its own, at the first start position after those of the players. */
	void SpawnBaseController() const;
	void AddMissions();
	/** Takes the forces out of the mission that stay away at the difficulty of this match. */
	void RemoveAbsentGroups() const;
	/** What the player may train; the host does this for both people in co-op. */
	void ApplyPlayerRules() const;
	/** Waits for the player's unit spawner, which every force on the map needs. */
	void TrySpawnForces();
	/** Units of waves and patrols cost supply and give it back when they die, so this also limits how many are alive. */
	void AddWaveSupply() const;
	void SpawnBuildings(const UWorldBuilderCatalog& Catalog);
	void SpawnGuards(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog, ARTSAsyncSpawner& Spawner);
	void SpawnWaves(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog);
	void SpawnAirDrop(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog);
	/** Attack waves and air drops wait for the patrols, which need their share of the supply first. */
	void StartTimedGroups();
	/** Starts the clock of one attack wave or air drop. */
	void StartTimedGroup(const FWorldBuilderGroup& Group);
	/** Sends one attack wave or air drop, and stops its timer after the last one. */
	void SendTimedGroup(int32 Key);
	/** @return Living squads and vehicles of the enemy, its base included. */
	int32 CountEnemyUnits() const;
	/** @return The place on the ground, where units can stand when there is such a place nearby. */
	FVector GetStandingPlace(const FVector2D& Position) const;

	int32 AddPendingSpawn(int32 Key);
	/** Safe to call twice for one spawn: a failed request can report itself in two ways. */
	void FinishPendingSpawn(int32 SpawnId, const TArray<AActor*>& Actors);
	UFUNCTION()
	void HandlePatrolSpawned(AEnemyWaveSpawner* Spawner, const TArray<AActor*>& Units);
	UFUNCTION()
	void HandleWaveSpawned(AEnemyWaveSpawner* Spawner, const TArray<AActor*>& Units);
	void HandleAirDropLanded(AEnemyAirDrop* AirDrop, AActor* Unit, int32 Key);
	/** A patrol that could not spawn at all only reports that it is finished. */
	UFUNCTION()
	void HandlePatrolFinished(AEnemyWaveSpawner* Spawner);
	/** Hands the objectives their targets once all of them are there, or when waiting longer makes no sense. */
	void TryStartObjectives();
	/** Advances every objective and ends a mission that is won or lost; co-op leaves the end to its director. */
	void JudgeObjectives();
	/** @return Whether the plates of a mission are on the screen; the objectives wait for them. */
	bool GetHasPlates() const;
	/** Runs every trigger that happens now; each runs once. */
	void JudgeTriggers();
	bool GetHappens(const FWorldBuilderTrigger& Trigger) const;
	void RunTrigger(const FWorldBuilderTrigger& Trigger);
	/** Starts an objective that waited for a trigger; does nothing the second time. */
	void StartObjective(int32 Index);
	void ShowObjective(int32 Index);
	void EndMission(EWorldBuilderOutcome Outcome);
	FWorldBuilderObjectiveSight LookAt(const FWorldBuilderObjective& Objective) const;
	int32 CountLivingTargets(const FWorldBuilderObjective& Objective) const;
	/** @return Units in a region of the player, or of both in co-op. */
	int32 CountPlayerUnitsIn(const FWorldBuilderPoint& Region) const;
	void WinMission() const;
	void LoseMission() const;
	/** @return Whether at least one target of the objective came into the level, dead or alive by now. */
	bool GetHadTargets(const FWorldBuilderObjective& Objective) const;
	void StopWithoutTargets(const FString& ObjectiveTitle);

	TSharedPtr<FWorldBuilderDocument> M_Document;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain = nullptr;

	// In the order of the map's objectives.
	UPROPERTY()
	TArray<TObjectPtr<UWorldBuilderObjectiveMission>> M_Objectives;

	// Not in co-op. Starts when the game's interface is ready, on every map.
	UPROPERTY()
	TObjectPtr<UMissionBase> M_KeepHQ = nullptr;

	// By key of the object or group. Units that died stay in the list, as pointers that are no longer valid.
	TMap<int32, TArray<TWeakObjectPtr<AActor>>> M_Actors;
	// Spawns that did not return yet: spawn id to key.
	TMap<int32, int32> M_PendingSpawns;
	TMap<TWeakObjectPtr<AEnemyWaveSpawner>, int32> M_PatrolSpawnIds;
	// Attack waves: which group a spawner belongs to.
	TMap<TWeakObjectPtr<AEnemyWaveSpawner>, int32> M_WaveKeys;
	// Attack waves and air drops, by key of the group.
	TMap<int32, FTimerHandle> M_SendTimerHandles;
	TMap<int32, int32> M_SentCounts;
	int32 M_LastSpawnId = 0;
	// In the order of the map's objectives; empty until they start.
	TArray<FWorldBuilderObjectiveProgress> M_Progress;
	double M_JudgedSeconds = 0.0;
	// Time that the objectives and triggers have counted.
	double M_PlayedSeconds = 0.0;
	uint32 M_HappenedTriggers = 0;
	double M_ForcesRequestedSeconds = 0.0;
	bool bM_IsCoop = false;
	bool bM_HasFailed = false;
	bool bM_HasRequestedForces = false;
	bool bM_HasStartedObjectives = false;
	FTimerHandle M_StartTimerHandle;
	FTimerHandle M_JudgeTimerHandle;
	FTimerHandle M_EndTimerHandle;
};
