// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "UObject/Object.h"

#include "NetSpikeBattleRunner.generated.h"

class ACPPController;
class AGameModeBase;
class FArchive;
class UNetConnection;
class UNetDriver;
class UWorld;

enum class ENetSpikeBattleStep : uint8
{
	Travel,
	WaitForMap,
	StartMatch,
	ProbeArena,
	Spawn,
	WaitForSoldiers,
	Phases,
	WaitForClient,
	WaitForJoinDone,
	Done
};

enum class ENetSpikeUnitKind : uint8
{
	Vehicle,
	Soldier,
	Building
};

/** One unit the host spawned and replicates. */
struct FNetSpikeBattleUnit
{
	TWeakObjectPtr<AActor> Actor;
	ENetSpikeUnitKind Kind = ENetSpikeUnitKind::Vehicle;
	int32 Owner = 0;
	// Where the unit was spawned; the march legs are measured from here.
	FVector Home = FVector::ZeroVector;
};

/** One timed part of the run; the host prints a marker line when it starts. */
struct FNetSpikeBattlePhase
{
	FString Name;
	double Seconds = 0.0;
	bool bNeedsClient = false;
	bool bMarch = false;
	bool bFight = false;
	float UnitHz = 20.f;
	int32 LagMs = 0;
	int32 LossPercent = 0;
};

/**
 * @brief Phase 0 of the multiplayer research (Docs/Multiplayer/HostModel_Design_Multiplayer.md section 13): a host
 * runs a large two-player battle with stock actor replication switched on per spawned unit, a second process joins
 * as a spectator, and both write what they see to CSV files so the views can be compared afterwards.
 * Created by the module when -NetSpikeRole=BattleHost or -NetSpikeRole=BattleClient is on the command line.
 * @note Measures an upper bound: every soldier is its own replicated actor and nothing is filtered or made dormant.
 * @note Changes no class of RTS_Survival; replication is switched on per spawned actor instance.
 */
UCLASS()
class UNetSpikeBattleRunner : public UObject
{
	GENERATED_BODY()

public:
	void Start(bool bIsHost);

private:
	bool Tick(float DeltaSeconds);

	// Host steps.
	void TickHost(double NowSeconds, float DeltaSeconds);
	void TickHost_Travel();
	void TickHost_WaitForMap(double NowSeconds);
	void TickHost_StartMatch(double NowSeconds);
	void TickHost_ProbeArena();
	void TickHost_Spawn(double NowSeconds);
	void TickHost_WaitForSoldiers(double NowSeconds);
	void TickHost_Phases(double NowSeconds);
	void TickHost_WaitForClient(double NowSeconds);
	void TickHost_WaitForJoinDone(double NowSeconds);

	void BuildSpawnPlan();
	void BuildPhases();
	bool TrySpawnPlannedUnit(UWorld& World, int32 PlanIndex);
	/** @brief Adds soldiers of the spawned squads that are not tracked yet. @return Soldiers tracked in total. */
	int32 CollectSoldiers();
	void SwitchReplicationOn();
	void BeginPhase(int32 PhaseIndex, double NowSeconds);
	void ApplyUnitHz(float UnitHz);
	void ApplyNetEmulation(int32 LagMs, int32 LossPercent) const;
	void OrderMarchLeg(bool bAwayFromHome);
	void OrderFight();
	void SetJoiningPlayersToSpectators(AGameModeBase& GameMode) const;
	void KeepGameRunning() const;
	bool TryGetGroundZ(const UWorld& World, const FVector& Location, float& OutGroundZ) const;
	UNetConnection* GetClientConnection() const;

	// Client.
	void TickClient(double NowSeconds);
	void RefreshClientTrackedActors(UWorld& World);

	// Both sides.
	void WriteSamples(double NowSeconds);
	void WriteSampleRow(double NowSeconds, const AActor& Actor, ENetSpikeUnitKind Kind, int32 Owner, uint64 NetId);
	void WriteStatsRow(double NowSeconds);
	void OpenCsvFiles();
	void CloseCsvFiles();
	void Finish(bool bPassed, const FString& Reasons);
	void OnNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType,
	                      const FString& ErrorString);
	const TCHAR* GetSideName() const;

	bool bM_IsHost = true;
	bool bM_IsFinished = false;
	bool bM_HasClientConnectStarted = false;
	bool bM_HasClientSeenUnits = false;
	ENetSpikeBattleStep M_Step = ENetSpikeBattleStep::Travel;
	int32 M_TickCount = 0;
	double M_StartRealSeconds = 0.0;
	double M_StepStartRealSeconds = 0.0;
	double M_LastSampleRealSeconds = 0.0;
	double M_LastStatsRealSeconds = 0.0;
	double M_LastRefreshRealSeconds = 0.0;
	double M_LastMarchOrderRealSeconds = 0.0;
	bool bM_MarchAwayFromHome = false;

	// Settings read from the command line.
	FString M_MapPath;
	FString M_ClientAddress;
	FString M_OutputDirectory;
	FVector M_ArenaCentre = FVector::ZeroVector;
	int32 M_VehiclesPerPlayer = 50;
	int32 M_SquadsPerPlayer = 50;
	int32 M_BuildingsPerPlayer = 20;
	float M_SeparationCm = 10000.f;
	float M_MarchCm = 3000.f;
	float M_PhaseScale = 1.f;
	int32 M_RateCapBytes = 0;

	// What to spawn where; filled once.
	struct FPlannedUnit
	{
		uint8 UnitType = 0;
		uint8 Subtype = 0;
		ENetSpikeUnitKind Kind = ENetSpikeUnitKind::Vehicle;
		int32 Owner = 1;
		FVector Location = FVector::ZeroVector;
		float YawDegrees = 0.f;
	};

	TArray<FPlannedUnit> M_SpawnPlan;
	int32 M_NextPlanIndex = 0;
	int32 M_SpawnFailures = 0;

	TArray<FNetSpikeBattleUnit> M_Units;
	// Squad controllers are not replicated (their client copies would spawn soldiers of their own); they take orders.
	TArray<TWeakObjectPtr<AActor>> M_SquadControllers;
	TArray<int32> M_SquadOwners;
	TArray<FVector> M_SquadHomes;
	int32 M_LastSoldierCount = 0;
	double M_SoldierCountStableSinceSeconds = 0.0;

	TArray<FNetSpikeBattlePhase> M_Phases;
	int32 M_PhaseIndex = INDEX_NONE;
	double M_PhaseStartRealSeconds = 0.0;
	float M_CurrentUnitHz = 20.f;
	FString M_CurrentPhaseName = TEXT("setup");

	// Per-second accumulators.
	int32 M_FramesThisSecond = 0;
	double M_FrameSecondsSum = 0.0;
	double M_FrameSecondsMax = 0.0;
	double M_ReplicateSecondsSum = 0.0;
	int32 M_SaturatedFrames = 0;

	// Client: replicated pawns it holds right now.
	TArray<TWeakObjectPtr<AActor>> M_ClientActors;

	TWeakObjectPtr<ACPPController> M_HostController;
	FArchive* M_SamplesFile = nullptr;
	FArchive* M_StatsFile = nullptr;
	FTSTicker::FDelegateHandle M_TickerHandle;
};
