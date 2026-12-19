// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawnerTypes.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementActor.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#include "EnemyAirPatrolBase.generated.h"

class AEnemyAirDrop;
class AEnemyAirPatrolBase;
class AEnemyController;
class UEnemyAirPatrolData;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEnemyAirPatrolLanded, AEnemyAirPatrolBase*, AirPatrolBase,
                                             const TArray<AActor*>&, Units);

/**
 * @brief Placed in a mission map as an enemy airfield: every PatrolIntervalSeconds (data asset) cargo planes land a
 * patrol on the LandingPoints pads, and the landed units patrol the PatrolPoints (both are diamonds to drag in the
 * viewport). A flight is skipped while any unit of the previous patrol lives. Once SendPatrolsToAttack is called (an
 * alarm) the living patrol and every later flight attack-move to the target instead of patrolling.
 * @note PatrolData: set the data asset (units per difficulty, pace) on the placed actor.
 */
UCLASS(Blueprintable)
class AEnemyAirPatrolBase : public AEnemyPlacementActor
{
	GENERATED_BODY()
	friend class FCoopEnemyPolicy;
public:
	AEnemyAirPatrolBase();

	/** @brief Starts the countdown to the first flight; does nothing while running. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Air Patrol")
	void StartAirPatrols();

	/** @brief No new flight starts; planes in the air still land and their patrol still goes out. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Air Patrol")
	void StopAirPatrols();

	/**
	 * @brief The living patrol stops patrolling and attack-moves to the target for good; later flights land and go
	 * straight for it.
	 * @param TargetLocation Where they attack (the player HQ).
	 * @return Units sent now.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Air Patrol")
	int32 SendPatrolsToAttack(const FVector TargetLocation);

	/**
	 * @brief SendPatrolsToAttack on every air patrol base in the world.
	 * @param WorldContextObject Any object in the mission world.
	 * @param TargetLocation Where they attack.
	 * @return Units sent now over all bases.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Air Patrol",
		meta = (WorldContext = "WorldContextObject"))
	static int32 SendAllAirPatrolsToAttack(const UObject* WorldContextObject, const FVector TargetLocation);

	/** @return Living units of the current patrol (the landed group, or the planes' cargo still on its way). */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Air Patrol")
	int32 GetLivingPatrolUnitCount() const;

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Air Patrol")
	int32 GetFlightCount() const { return M_FlightCount; }

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Air Patrol")
	bool GetIsAttacking() const { return bM_IsAttacking; }

	// A patrol landed and got its orders (patrol or attack).
	UPROPERTY(BlueprintAssignable, Category = "Air Patrol")
	FOnEnemyAirPatrolLanded OnPatrolLanded;

	virtual FColor GetPlacementColor() const override;
	virtual FString GetConfigurationProblem() const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FString GetPlacementKindName() const override;
	virtual FName GetPlacementId() const override { return AirPatrolId; }
	virtual UTexture2D* GetEditorSpriteTexture() const override;
	virtual void BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const override;
	virtual void OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty) override;
	virtual void OnEnemyAINeverReady() override;

	// Name shown above the actor in the editor; also prefixes the runtime air drops.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Patrol")
	FName AirPatrolId = NAME_None;

	// Units per difficulty, pace, delivery and patrol behaviour.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Patrol")
	TObjectPtr<UEnemyAirPatrolData> PatrolData = nullptr;

	// Off: waits until a mission calls StartAirPatrols.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Patrol")
	bool bStartOnBeginPlay = true;

	// Where the cargo planes land (relative to the actor; drag the diamonds). The units are spread over them in turn.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Patrol|Points", meta = (MakeEditWidget = "true"))
	TArray<FVector> LandingPoints;

	// The patrol loop (relative to the actor; drag the diamonds); at least two, visited at random.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Patrol|Points", meta = (MakeEditWidget = "true"))
	TArray<FVector> PatrolPoints;

	// Optional: no flight starts once this actor is destroyed (the airfield's command post or a radio mast).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Patrol")
	TObjectPtr<AActor> FlightsOnlyWhileAlive = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Patrol|Minimap")
	FEnemyWaveSpawnerMinimapSettings Minimap;

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UTexture2D> M_AirPatrolSprite = nullptr;
#endif

	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController = nullptr;

	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;

	// The air drops of the flight on its way; destroyed once their planes are gone.
	UPROPERTY()
	TArray<TObjectPtr<AEnemyAirDrop>> M_ActiveDrops;

	// The current patrol: units landed so far by the running flight, then the patrol in the field.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_PatrolUnits;

	// The minimap marker that follows the current patrol.
	UPROPERTY()
	FEnemyWaveSpawnerMinimapMarker M_Marker;

	FTimerHandle M_NextFlightTimerHandle;
	FTimerHandle M_MinimapTimerHandle;

	FVector M_AttackTarget = FVector::ZeroVector;
	int32 M_FlightCount = 0;
	int32 M_ExpectedUnits = 0;
	bool bM_IsRunning = false;
	bool bM_IsAttacking = false;
	// True between a flight's take-off and its patrol getting orders.
	bool bM_FlightInProgress = false;

	bool GetIsValidEnemyController() const;
	bool GetIsValidPatrolData() const;
	bool GetIsPreviousPatrolAlive() const;
	bool GetAreFlightsAllowed() const;

	// ----- Flights -----
	void OnFlightDue();
	void ScheduleNextFlight();
	void LaunchFlight();
	/**
	 * @brief Splits the difficulty's units over the landing pads in turn.
	 * @param WorldPads The pads in world space.
	 * @return One unit list per pad (empty lists for unused pads).
	 */
	TArray<FEnemyAirDropUnits> SplitUnitsOverPads(const TArray<FVector>& WorldPads) const;
	bool SpawnPadDrop(const FVector& PadLocation, const FEnemyAirDropUnits& PadUnits, const int32 PadIndex);
	void HandleUnitDelivered(AEnemyAirDrop* AirDrop, AActor* Unit);
	UFUNCTION()
	void HandleAirDropFinished(AEnemyAirDrop* AirDrop);

	// ----- Orders -----
	void DispatchPatrol();
	TArray<AActor*> GetLivingPatrolUnits() const;
	void OrderPatrol(const TArray<AActor*>& Units) const;
	int32 OrderAttack(const TArray<AActor*>& Units) const;

	// ----- Minimap -----
	void StartMinimapMarker(const TArray<AActor*>& Units);
	void UpdateMinimapMarker();
	void RemoveMinimapMarker();
};
