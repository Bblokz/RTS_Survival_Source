// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyTypes.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "Subsystems/WorldSubsystem.h"

#include "EnemyPlacementTestSubsystem.generated.h"

class AConvoy;
class AEnemyController;
class AEnemyConvoyRoute;
class AEnemyStrongpoint;
class AEnemyWaveSpawner;
class ASquadController;
class UConvoyDefinition;

/**
 * @brief -EnemyPlacementValidate on a mission map with an enemy controller (UT_EnemyAI): places a strongpoint and
 * convoy routes near the camera and checks posts, facing, dig-in, the trench base, reinforcements, the release to
 * direct control, the cleared event, convoy guard tiers per difficulty, waiting convoys, truck tallies, the owning
 * building stop, the fallback route and that nothing shows in game. Writes Saved/EnemyPlacementTest/results.txt and quits.
 * Only built with RTS_WITH_MAP_TESTS.
 */
UCLASS()
class UEnemyPlacementTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual TStatId GetStatId() const override;
	virtual void Tick(const float DeltaTime) override;
	// The controller pauses mission maps at start; the test unpauses it.
	virtual bool IsTickableWhenPaused() const override
	{
		return true;
	}

private:
	// Steps of the scripted run, each taken once its time since the test started has passed.
	enum class EStep : uint8
	{
		WaitingForStart,
		CheckGarrison,
		KillConvoyTruck,
		CheckReleaseAndReinforcements,
		EndFirstConvoy,
		CheckCleared,
		EndSecondConvoy,
		CheckRoutes,
		Finished
	};

	EStep M_Step = EStep::WaitingForStart;
	double M_TestStartSeconds = -1.0;
	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;
	int32 M_ExpectedDefenders = 0;

	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController;

	UPROPERTY()
	TObjectPtr<AEnemyStrongpoint> M_Strongpoint;

	UPROPERTY()
	TObjectPtr<AEnemyWaveSpawner> M_ReinforcementSpawner;

	UPROPERTY()
	TObjectPtr<AEnemyConvoyRoute> M_ConvoyRoute;

	UPROPERTY()
	TObjectPtr<AEnemyConvoyRoute> M_DeadBuildingRoute;

	// Main points end off the navmesh, so its convoy must launch on FallbackRoutePoints.
	UPROPERTY()
	TObjectPtr<AEnemyConvoyRoute> M_FallbackRoute;

	UPROPERTY()
	TObjectPtr<UConvoyDefinition> M_ConvoyDefinition;

	UPROPERTY()
	TArray<TWeakObjectPtr<AConvoy>> M_StartedConvoys;

	TArray<int32> M_StartedGuardTiers;
	TArray<int32> M_StartedTruckCounts;
	int32 M_KilledTrucksInFirstConvoy = 0;
	// The lead truck that carried the convoy's minimap icon when it was killed; the icon must move off it.
	TWeakObjectPtr<AActor> M_KilledIconTruck;
	int32 M_ReleasedUnitsRegistered = 0;
	bool bM_ReleasedSquad = false;
	TArray<EConvoyOutcome> M_ConvoyOutcomes;
	int32 M_GarrisonSpawnedBroadcasts = 0;
	int32 M_ReleasedUnitCount = 0;
	int32 M_ReinforcementsBroadcasts = 0;
	int32 M_ClearedBroadcasts = 0;
	int32 M_RouteFinishedBroadcasts = 0;
	int32 M_DeadRouteFinishedBroadcasts = 0;
	int32 M_FallbackConvoysStarted = 0;
	bool bM_FallbackConvoyUsedFallback = false;
	double M_SecondConvoyStartSeconds = -1.0;
	double M_GarrisonSpawnedSeconds = -1.0;
	double M_LastStepSeconds = 0.0;
	FVector M_Center = FVector::ZeroVector;

	TArray<FString> M_Lines;
	int32 M_Failed = 0;

	UFUNCTION()
	void OnGarrisonSpawned(AEnemyStrongpoint* Strongpoint, const TArray<AActor*>& Units);

	UFUNCTION()
	void OnGarrisonReleased(AEnemyStrongpoint* Strongpoint, const TArray<AActor*>& Units);

	UFUNCTION()
	void OnReinforcementsCalled(AEnemyStrongpoint* Strongpoint);

	UFUNCTION()
	void OnStrongpointCleared(AEnemyStrongpoint* Strongpoint);

	UFUNCTION()
	void OnConvoyStarted(AEnemyConvoyRoute* Route, AConvoy* Convoy);

	UFUNCTION()
	void OnConvoyFinished(AEnemyConvoyRoute* Route, AConvoy* Convoy, EConvoyOutcome Outcome);

	UFUNCTION()
	void OnRouteFinished(AEnemyConvoyRoute* Route);

	UFUNCTION()
	void OnDeadRouteFinished(AEnemyConvoyRoute* Route);

	UFUNCTION()
	void OnFallbackConvoyStarted(AEnemyConvoyRoute* Route, AConvoy* Convoy);

	bool GetIsValidEnemyController() const;
	bool GetIsValidStrongpoint() const;
	bool GetIsValidReinforcementSpawner() const;
	bool GetIsValidConvoyRoute() const;
	bool GetIsValidDeadBuildingRoute() const;
	bool GetIsValidFallbackRoute() const;
	bool GetIsValidConvoyDefinition() const;

	double GetTestSeconds() const;
	void StartTest();
	void TickSteps();
	// True once the event and wait of the current step have passed.
	bool GetIsCurrentStepDue() const;
	// Runs the current step and moves on to the next one.
	void RunCurrentStep();
	void AdvanceStep(const EStep NextStep);
	bool GetHasFirstConvoyIcon() const;
	bool GetHasLivingTruckOrFinishedFirstConvoy() const;
	void SpawnStrongpoint();
	void ConfigureStrongpoint(AEnemyStrongpoint& Strongpoint) const;
	void SpawnReinforcementSpawner();
	void SpawnConvoyRoutes();

	/**
	 * @brief Spawns a convoy route with the test's timing and guard tiers, not started yet, so a caller can still
	 * change its points or bind its events first.
	 * @param Location World location of the route actor; its route points are relative to it.
	 * @param RouteId The designer ID, as found by AEnemyConvoyRoute::FindEnemyConvoyRoute.
	 * @return The route, or null when it could not be spawned.
	 */
	AEnemyConvoyRoute* SpawnConfiguredRoute(const FVector& Location, const FName RouteId);
	bool FindDrivableRouteStart(FVector& InOutStart) const;
	void SpawnFallbackRoute(const FVector& DrivableStart);
	void CheckFallbackRoute();
	void CheckGarrison();

	/**
	 * @brief Checks that a defender stands on its post and that a tank also faces the post's yaw.
	 * @param Defender The spawned unit; a squad counts where its soldiers stand.
	 * @param PostIndex Index of the defender's post in the strongpoint's Posts.
	 */
	void CheckDefenderOnPost(const AActor* Defender, const int32 PostIndex);
	void CheckDigIn();
	void CheckTrenchBase();
	void KillDefenders(const bool bOnlyDugIn);
	void KillUnit(AActor* Unit) const;
	void KillSquadSoldiers(ASquadController& Squad) const;
	bool GetIsStepDue(const double DueSeconds) const;
	void CheckReleaseAndReinforcements();
	void CheckCleared();
	void KillFirstConvoyTruck();
	void KillRemainingConvoyTrucks();
	void CheckFirstConvoyFinished();
	// The convoy icon rides a truck and is drawn; the launch lit the route for about 10 s once the minimap painted.
	void CheckConvoyMinimapIconAndRouteHighlight(const AConvoy& Convoy);
	void CheckConvoyIconMovedOffKilledTruck();
	void EndNewestConvoy();
	void CheckRoutes();
	int32 GetExpectedGuardTier(const int32 ConvoyIndex) const;
	void CheckNothingVisibleInGame(const AActor* PlacedActor, const FString& Name);
	void Evaluate();

	/**
	 * @brief Adds one PASS or FAIL line to the results file; any FAIL makes the summary fail.
	 * @param bCondition True when the check passed.
	 * @param Name Short snake_case name of the check, the same on every run so results can be compared.
	 * @param Detail Measured values, to tell why a check failed.
	 */
	void Check(const bool bCondition, const FString& Name, const FString& Detail);
	bool FindNavigableCenter(FVector& OutCenter) const;
};
