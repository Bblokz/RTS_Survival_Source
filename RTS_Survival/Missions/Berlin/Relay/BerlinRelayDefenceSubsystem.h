// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BerlinRelayDefenceSubsystem.generated.h"

class AEnemyController;
class ICommands;
class UWidgetComponent;

/** One unit on its way to the relay bunker, or posted at it. */
struct FBerlinRelayDefender
{
	TWeakObjectPtr<AActor> Unit;
	// Points to the bunker that one move can reach each; the last one is the unit's own post.
	TArray<FVector> Legs;
	int32 NextLeg = 0;
	// Infantry that was far away breaks off and runs to the bunker before it fights again.
	bool bFallsBack = false;
	bool bOrdered = false;
	double LastOrderSeconds = 0.;
	// Closest it has come to the current leg; moving away again means another system ordered it.
	double ClosestCm = 0.;
};

/**
 * @brief The Zoo relay bunker while the player holds it (Berlin, solo and co-op). The enemy's patrols and attack
 * waves stop going for the player's base and defend the bunker instead: vehicles and nearby infantry attack-move to
 * it, infantry far away first retreats to it. New waves that start during the hold are caught as well. Garrisons,
 * strongpoints, a battalion that still gathers and fleeing runners keep their own orders.
 * Also shows the transfer's seconds in blue above the bunker.
 * Solo: Mission_Berlin_HoldRelay calls the three functions; co-op: the host's mission effects and each side's HUD.
 */
UCLASS()
class UBerlinRelayDefenceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBerlinRelayDefenceSubsystem* Get(const UObject* WorldContextObject);

	/**
	 * @brief From now on the enemy's patrols and attack waves defend the bunker. Call when the transfer starts.
	 * @param WorldContextObject Any object in the mission world.
	 * @param BunkerLocation Middle of the bunker's room, on the ground.
	 */
	UFUNCTION(BlueprintCallable, Category = "Berlin|Relay",
		meta = (DefaultToSelf = "WorldContextObject", HidePin = "WorldContextObject"))
	static void StartRelayDefence(const UObject* WorldContextObject, const FVector& BunkerLocation);

	/** @brief The transfer is done: the defenders go back to the enemy AI and the seconds above the bunker go away. */
	UFUNCTION(BlueprintCallable, Category = "Berlin|Relay",
		meta = (DefaultToSelf = "WorldContextObject", HidePin = "WorldContextObject"))
	static void StopRelayDefence(const UObject* WorldContextObject);

	/**
	 * @brief Shows how many seconds of the transfer are done, in blue above the bunker.
	 * @param WorldContextObject Any object in the mission world.
	 * @param Seconds Seconds done.
	 * @param TotalSeconds Seconds the whole transfer takes.
	 * @param bPlayerInside Player infantry is in the bunker.
	 * @param bEnemyInside Enemy infantry is in the bunker; the transfer waits.
	 */
	UFUNCTION(BlueprintCallable, Category = "Berlin|Relay",
		meta = (DefaultToSelf = "WorldContextObject", HidePin = "WorldContextObject"))
	static void ShowRelayProgress(const UObject* WorldContextObject, int32 Seconds, int32 TotalSeconds,
		bool bPlayerInside, bool bEnemyInside);

	UFUNCTION(BlueprintCallable, Category = "Berlin|Relay",
		meta = (DefaultToSelf = "WorldContextObject", HidePin = "WorldContextObject"))
	static void HideRelayProgress(const UObject* WorldContextObject);

	/** @return Whether this unit defends the bunker now, so no other system may order it. */
	static bool GetIsDefending(const AActor* Unit);

	bool GetIsDefenceRunning() const { return bM_IsRunning; }
	int32 GetDefenderCount() const { return M_Defenders.Num(); }
	int32 GetFallenBackCount() const { return M_FallenBackCount; }
	FText GetShownProgress() const;

	virtual void Deinitialize() override;

private:
	TArray<FBerlinRelayDefender> M_Defenders;
	TSet<TWeakObjectPtr<AActor>> M_DefendingUnits;
	FVector M_Bunker = FVector::ZeroVector;
	// The way planned last; units that stand close to its start use it too.
	TArray<FVector> M_SharedLegs;
	FVector M_SharedFrom = FVector::ZeroVector;
	FTimerHandle M_SweepTimer;
	int32 M_FallenBackCount = 0;
	int32 M_NextPost = 0;
	bool bM_IsRunning = false;

	UPROPERTY()
	TWeakObjectPtr<UWidgetComponent> M_ProgressComponent = nullptr;

	void Start(const FVector& BunkerLocation);
	void Stop();
	void Sweep();
	AEnemyController* FindEnemyController() const;

	/** @brief Every attacking or patrolling unit: members of attack and patrol formations, and those at a player HQ. */
	TArray<AActor*> FindAttackersAndPatrols(const AEnemyController& Controller) const;
	bool GetMayDefend(AActor* Unit) const;
	/**
	 * @brief Has M_SharedLegs lead from this place to the bunker.
	 * @param From Where a unit stands.
	 * @param bInOutMayPlan Whether this sweep may still search a new way; false after it did.
	 * @return False when the unit must wait for the next sweep.
	 */
	bool PlanRoute(const FVector& From, bool& bInOutMayPlan);
	/** @brief Adds the unit with the way PlanRoute prepared. */
	void Enlist(AActor& Unit);
	/** @brief Takes the unit out of its formation and the AI's pool, so nothing else orders it. */
	static void TakeFromOtherOrders(AActor& Unit, AEnemyController& Controller);
	/** @brief Sends a defender on to its next point, or again to the same one when it stands or was called away. */
	void Advance(FBerlinRelayDefender& Defender, AEnemyController& Controller, double Now);
	static bool OrderTo(FBerlinRelayDefender& Defender, AActor& Unit, const FVector& Point);
	FVector PickPost(bool bIsInfantry);

	UWidgetComponent* EnsureProgressComponent();
};
