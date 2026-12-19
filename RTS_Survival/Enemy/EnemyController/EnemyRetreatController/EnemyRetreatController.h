// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EnemyRetreatData.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "EnemyRetreatController.generated.h"

class AEnemyController;
class ICommands;

#if !UE_BUILD_SHIPPING || RTS_WITH_MAP_TESTS
// Test hook: every unit of a retreat reached its retreat location, after this many seconds.
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnRetreatAllUnitsReachedForTest, int32 /*RetreatID*/, float /*SecondsTaken*/);
#endif
class URTSGameInstance;

/**
 * @brief Tracks retreating units so the enemy controller can regroup or clean them up safely.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UEnemyRetreatController : public UActorComponent
{
	GENERATED_BODY()
	friend class FCoopEnemyPolicy;
public:
	UEnemyRetreatController();

	void InitRetreatController(AEnemyController* EnemyController);

	/**
	 * @brief Keeps retreat state centralized so counterattacks happen consistently.
	 * @param RetreatingSquadControllers Squads that are retreating using the retreat command.
	 * @param ReverseRetreatUnits Units that should reverse-move to their retreat location.
	 * @param CounterattackLocation Target location used for the follow-up attack.
	 * @param PostRetreatCounterStrategy Strategy that determines what to do after retreat.
	 * @param TimeTillCounterAttackAfterLastRetreatingUnitReached Delay after the last unit reaches retreat.
	 * @param MaxTimeWaitTillCounterAttack Hard timeout before triggering a counterattack.
	 */
	void StartRetreat(
		const TArray<FRetreatElement>& RetreatingSquadControllers,
		const TArray<FRetreatElement>& ReverseRetreatUnits,
		const FVector& CounterattackLocation,
		const EPostRetreatCounterStrategy PostRetreatCounterStrategy,
		const float TimeTillCounterAttackAfterLastRetreatingUnitReached,
		const float MaxTimeWaitTillCounterAttack);

	// True while the unit belongs to a retreat that has not turned into its counterattack yet.
	bool GetIsUnitRetreating(const AActor* UnitActor) const;

#if !UE_BUILD_SHIPPING || RTS_WITH_MAP_TESTS
	FOnRetreatAllUnitsReachedForTest OnRetreatAllUnitsReachedForTest;
#endif

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController = nullptr;

	// Tracks active retreat waves and their timers for counterattacks.
	TArray<FEnemyRetreatData> M_ActiveRetreats;

	FTimerHandle M_RetreatCheckTimerHandle;
	int32 M_LastRetreatID = -1;
	int32 M_CachedGenerationSeed = 0;
	mutable int32 M_SeedDecisionCounter = 0;

	bool EnsureEnemyControllerIsValid() const;
	void CacheGenerationSeedFromGameInstance();
	int32 GetSeededIndex(const int32 OptionCount, const int32 DecisionSalt = 0) const;

	void StartRetreatCheckTimer();
	void StopRetreatCheckTimerIfIdle();

	void CheckRetreatingUnits();

	void CleanupInvalidRetreatUnits(FEnemyRetreatData& RetreatData) const;
	void ClearRetreatTimers(FEnemyRetreatData& RetreatData) const;
	void DestroyRetreatUnit(ICommands* Commands) const;
	void DestroyRetreatElements(const TArray<FRetreatElement>& RetreatElements) const;
	bool GetHasReachedRetreatLocation(const ICommands* Commands, const FVector& RetreatLocation) const;
	/**
	 * @brief An idle unit far short of its retreat location stopped on a partial path (navmesh search limit): it is
	 * sent again while that still brings it closer, so runners do not vanish short of their rally point.
	 * @param Commands The retreating unit.
	 * @param RetreatElement Its element; the progress counters are updated.
	 * @param Target The point the unit is on its way to (a leg point or the retreat location).
	 * @return True when the retreat order should be sent again instead of counting the unit as arrived.
	 */
	bool GetShouldReissueIdleRetreat(const ICommands* Commands, FRetreatElement& RetreatElement,
	                                 const FVector& Target) const;

	/**
	 * @brief A long retreat walks its legs: at a leg (or when the unit cannot get any closer to it) the order goes on
	 * to the next leg, then to the retreat location; an idle unit short of its leg is sent again.
	 * @param Commands The retreating unit.
	 * @param RetreatElement Its element; NextLegIndex advances.
	 * @param bUseReverseMove Vehicles reverse, squads run.
	 */
	void AdvanceRetreatLeg(ICommands* Commands, FRetreatElement& RetreatElement, const bool bUseReverseMove) const;

	bool TryReissueRetreatOrder(ICommands* Commands, const FVector& RetreatLocation, const bool bUseReverseMove) const;
	void DrawDebugTextAtLocation(const FString& Message, const FVector& Location, const FColor& Color) const;
	void ProcessRetreatElementsForCheck(
		FEnemyRetreatData& RetreatData,
		TArray<FRetreatElement>& RetreatElements,
		const bool bUseReverseMove,
		bool& bAllUnitsReached);

	void OnCounterAttackTimerExpired(const int32 RetreatID, const FString& TriggerReason);
	void TriggerCounterAttack(FEnemyRetreatData& RetreatData, const FString& TriggerReason);
	FVector GetAverageLocationFromRetreatData(const FEnemyRetreatData& RetreatData) const;

	int32 GenerateRetreatID();
};
