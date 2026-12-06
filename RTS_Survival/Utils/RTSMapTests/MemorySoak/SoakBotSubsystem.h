// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

#include "SoakBotSubsystem.generated.h"

class ACPPController;
class ANomadicVehicle;
class ATankMaster;
class UTrainerComponent;
class UPlayerResourceManager;
enum class EBuildingExpansionType : uint8;
enum class ENomadicSubtype : uint8;

/** What the bot's single placement slot is doing; nomadic and BXP placement share the controller's one preview. */
enum class ESoakPlacementStep : uint8
{
	Idle,
	// A BXP option was clicked; its expansion loads before it waits for the placement click.
	WaitForBxpLoad,
	// The BXP waits for the click; one spot is tried per decision.
	PlaceBxp,
};

/** The BXP the bot is placing and how far it got. */
struct FSoakBxpPlacement
{
	TWeakObjectPtr<ANomadicVehicle> Owner;
	EBuildingExpansionType ExpansionType = static_cast<EBuildingExpansionType>(0);
	double StepStartGameSeconds = 0.0;
	int32 SpotsTried = 0;
};

/** The army the bot keeps, the losses it counts and the waves it sends. */
struct FSoakArmyState
{
	TSet<TWeakObjectPtr<AActor>> KnownUnits;
	double NextAttackGameSeconds = 0.0;
};

/** Truck deploy attempts per truck, so a truck that cannot find a spot is not retried every decision. */
struct FSoakTruckState
{
	double NextAttemptGameSeconds = 0.0;
	double OrderedGameSeconds = -1.0;
	int32 FailedAttempts = 0;
};

/**
 * @brief Plays the human side of a mission unattended for memory soaks (-RTSSoak): starts the game, trains
 * harvesters and sends them to harvest, trains building trucks and deploys them around the base, builds
 * expansions, keeps an army and sends it at the enemy in waves; restarts the map when the mission ends. Everything
 * goes through the player's own paths (training menu clicks, nomadic placement, BXP placement, unit commands).
 * Counts what it did in RTS_SOAK lines; -RTSSoakMinutes=N ends the run with RTS_SOAK RESULT and quits.
 * Only created in builds with RTS_WITH_MAP_TESTS; pairs with UMemoryLogSubsystem.
 */
UCLASS()
class RTS_SURVIVAL_API USoakBotSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	// --- Flow ---
	void ReadCommandLine();
	bool TickStartGame();
	void DismissDifficultyPicker() const;
	void ContinueTutorialOvertakes() const;
	void KeepGameUnpaused() const;
	void ApplyGameSpeed() const;
	bool TickMissionEndOrReload();
	void ReloadMap(const FString& Reason);
	bool TickRunEnd();
	void TickSampleAfterLoad();
	void Decide();
	void LogSummary(const FString& Tag) const;

	// --- Skirmish opponent (-RTSSoakSkirmish) ---
	void TrySpawnSkirmishOpponent();
	bool TryFindSkirmishAnchor(FVector& OutAnchor);
	void SpawnSkirmishResources(const FVector& Anchor) const;

	// --- Economy ---
	void TickResourceFloor();
	void TopUpResources(UPlayerResourceManager& ResourceManager) const;
	void StartHarvestersWithoutOrders();

	// --- Base ---
	void DeployIdleTrucks();
	bool TryDeployTruck(ANomadicVehicle& Truck);
	bool TryGetDeploySpot(FVector& OutSpot);
	void FastForwardStalledDeploys();
	void TickBxpPlacement();
	void TryStartBxp();
	bool TryGetBxpClickLocation(FVector& OutClickLocation) const;
	void CancelBxpPlacement();

	// --- Training ---
	void TrainAtIdleTrainers();
	bool TryTrainAt(ANomadicVehicle& Building, UTrainerComponent& Trainer);
	bool GetWantsOption(const FTrainingOption& Option) const;

	// --- Army ---
	void TrackArmyLosses();
	void TickAttackWave();
	AActor* PickAttackTarget() const;

	// --- Queries ---
	ACPPController* GetController() const;
	TArray<ANomadicVehicle*> GetPlayerNomadics() const;
	TArray<AActor*> GetArmyUnits() const;
	TArray<ATankMaster*> GetHarvesters() const;
	int32 CountNomadicsOfSubtype(ENomadicSubtype Subtype) const;
	bool GetGroundLocation(const FVector2D& Point, FVector& OutGround) const;
	double GetGameSeconds() const;

	bool bM_HasStartedGame = false;
	bool bM_IsReloading = false;
	bool bM_HasSampledAfterLoad = false;
	// The skirmish opponent is added once per world (map load).
	bool bM_HasTriedSkirmish = false;
	double M_NextDecisionGameSeconds = 0.0;
	double M_NextSummaryRealSeconds = 0.0;
	double M_MissionEndSeenRealSeconds = -1.0;
	double M_WorldStartRealSeconds = 0.0;
	double M_LowResourcesSinceGameSeconds = -1.0;
	double M_NextBxpGameSeconds = 0.0;
	ESoakPlacementStep M_PlacementStep = ESoakPlacementStep::Idle;
	FSoakBxpPlacement M_BxpPlacement;
	FSoakArmyState M_Army;
	TMap<TWeakObjectPtr<ANomadicVehicle>, FSoakTruckState> M_Trucks;
	// Options the menu refused (mission lock, requirement) are skipped for a while instead of clicked every decision.
	TMap<FTrainingOption, double> M_BlockedOptionsUntil;
	FRandomStream M_Random;
};
