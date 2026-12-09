// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WorldFreezeChainManager.generated.h"

class AGeneratorWorldCampaign;
class AWorldPlayerController;
class AWorldFreezeRelay;
class AWorldFreezeRelayVolley;
enum class EWorldRelayAttackState : uint8;
class UWorldCampaignProgressManager;
struct FWorldEnemyTurnState;
struct FWorldEnemyTurnSummary;
struct FWorldFreezeChainRoad;

/**
 * @brief The freeze relay chain as it stands now, derived from the map and the saved enemy state.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWorldFreezeChainSnapshot
{
	GENERATED_BODY()

	/** Places the chain passes, the freeze engine first, the player's HQ last. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Campaign|Freeze Chain")
	TArray<FGuid> RouteAnchorKeys;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Campaign|Freeze Chain")
	TArray<FVector> RouteLocations;

	/** One relay stands beside every road of the route; slot 0 is the road at the engine. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Campaign|Freeze Chain")
	int32 RelaySlotCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Campaign|Freeze Chain")
	int32 RelaysBuilt = 0;

	/** Relays that work, counted from the engine; the roads of these slots are frozen. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Campaign|Freeze Chain")
	int32 WorkingRelays = 0;

	/** INDEX_NONE while the chain is whole. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Campaign|Freeze Chain")
	int32 DestroyedRelaySlot = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Campaign|Freeze Chain")
	int32 RelayRebuildDebt = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWorldFreezeChainChanged, const FWorldFreezeChainSnapshot&, Snapshot);

/**
 * @brief Owns the freeze relay chain on the campaign map: works out where it runs and how far it has come, draws
 * the relays and the frozen roads, tells a mission how many freeze strikes it gets, and lets a relay be destroyed.
 * Lives on AWorldPlayerController. Nothing of its own is saved: the chain follows from the map and the enemy state.
 *
 * @note InitializeFreezeChain: the controller calls it once the map, the roads and the enemy state exist.
 */
UCLASS(ClassGroup=(WorldCampaign), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UWorldFreezeChainManager : public UActorComponent
{
	GENERATED_BODY()

public:
	UWorldFreezeChainManager();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * @brief Works out the route, draws the chain and starts following the enemy turns.
	 * @param WorldPlayerController Controller that owns the progress manager, the generator and the road renderer.
	 */
	void InitializeFreezeChain(AWorldPlayerController* WorldPlayerController);

	/** Recomputes the chain from the saved state and redraws relays and frost. */
	UFUNCTION(BlueprintCallable, Category = "World Campaign|Freeze Chain")
	void RefreshFreezeChain();

	UFUNCTION(BlueprintPure, Category = "World Campaign|Freeze Chain")
	FWorldFreezeChainSnapshot GetFreezeChainSnapshot() const { return M_Snapshot; }

	/** @return Where the relay of a slot stands; false for a slot the route does not have. */
	UFUNCTION(BlueprintPure, Category = "World Campaign|Freeze Chain")
	bool TryGetRelayLocation(int32 RelaySlot, FVector& OutLocation) const;

	/** @return Where the newest working relay stands: the head of the chain. false while no relay works. */
	bool TryGetChainHeadLocation(FVector& OutLocation) const;

	/**
	 * @brief Whether a place lies in frozen ground.
	 * @param WorldLocation Place on the map.
	 * @return true when a mission fought there gives the Soviets the freeze strike.
	 */
	UFUNCTION(BlueprintPure, Category = "World Campaign|Freeze Chain")
	bool GetIsLocationFrozen(const FVector& WorldLocation) const;

	/** @return Freeze strikes for a mission fought at this place; 0 off frozen ground. */
	UFUNCTION(BlueprintPure, Category = "World Campaign|Freeze Chain")
	int32 GetFreezeStrikeCountAt(const FVector& WorldLocation) const;

	/**
	 * @brief The player destroyed a relay: everything beyond it thaws and the enemy owes the rebuild cost.
	 * @param RelaySlot Slot of the relay, counted from the engine.
	 * @return false when that relay is not standing (not built yet, or another relay already lies destroyed).
	 */
	UFUNCTION(BlueprintCallable, Category = "World Campaign|Freeze Chain")
	bool DestroyRelay(int32 RelaySlot);

	/**
	 * @brief What the player can do with a relay now: reads the chain and which places the player holds.
	 * @param RelaySlot Slot of the relay, counted from the engine.
	 * @return CanAttack only for a working relay whose road touches a place the player holds.
	 */
	EWorldRelayAttackState GetRelayAttackState(int32 RelaySlot) const;

	/**
	 * @brief Stable id of a relay slot for systems that key on a guid (the operation map pool, the mission seed).
	 * @param RelaySlot Slot of the relay.
	 * @return Made from the two places of the slot's road; invalid for a slot the route does not have.
	 */
	FGuid GetRelayKey(int32 RelaySlot) const;

	/**
	 * @brief Shows one relay lobbing a frost shell down its road, toward the player's HQ. Visual only.
	 * @param RelaySlot Slot of the relay, counted from the engine.
	 * @param DelaySeconds Wait before the launch.
	 * @param bPlaysSound Whether this shell is heard.
	 * @return false for a relay that does not work, lies under fog, or when nothing is rendered.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Campaign|Freeze Chain")
	bool FireRelay(int32 RelaySlot, float DelaySeconds, bool bPlaysSound);

	/** Every working relay in sight fires, the relay at the engine first. @return Shells fired. */
	UFUNCTION(BlueprintCallable, Category = "World Campaign|Freeze Chain")
	int32 FireRelayVolley();

	/** After every change of the chain: growth, a destroyed relay, a rebuild. */
	UPROPERTY(BlueprintAssignable, Category = "World Campaign|Freeze Chain")
	FOnWorldFreezeChainChanged OnFreezeChainChanged;

	/** @return Freeze points paid over the whole campaign: finished stages plus the progress in the running one. */
	static int32 GetFreezePointsPaid(const FWorldEnemyTurnState& EnemyTurnState);

	/** @return Sum of all stage costs. */
	static int32 GetFreezePointsForAllStages();

private:
	UFUNCTION()
	void HandleEnemyTurnFinished(const FWorldEnemyTurnSummary& Summary);

	void HandleIdleVolleyTimer();
	void StartIdleVolleyTimer();

	/**
	 * @brief Works out where a relay's shell starts and lands.
	 * @param RelaySlot Slot of the relay.
	 * @param OutMuzzleLocation Top of the relay piece, moved by the muzzle offset of the settings.
	 * @param OutImpactLocation A point on the way to the next place toward the player's HQ.
	 * @return false for a relay that does not work or lies under fog.
	 */
	bool TryGetRelayShot(int32 RelaySlot, FVector& OutMuzzleLocation, FVector& OutImpactLocation) const;
	const AWorldFreezeRelay* FindRelayActor(int32 RelaySlot) const;
	AWorldFreezeRelayVolley* GetOrSpawnRelayVolley();

	void BuildRoute();
	void UpdateSnapshotFromState();
	void RedrawRelays();
	void RedrawFrost() const;
	void ClearRelayMeshes();
	void LogSnapshot() const;

	/** @return The relay's place: beside the road, halfway between the two places of its slot. */
	FVector GetRelayLocationForSlot(int32 RelaySlot) const;

	/** @return Places with a mission or enemy item the player has not cleared: the player holds nothing behind them. */
	TSet<FGuid> GatherEnemyHeldAnchorKeys() const;

	/** @return Every road of the map as the chain rules see them. */
	TArray<FWorldFreezeChainRoad> GatherRoads() const;

	const FWorldEnemyTurnState* GetEnemyTurnState() const;
	FWorldEnemyTurnState* GetMutableEnemyTurnState() const;
	bool GetIsValidWorldPlayerController() const;
	bool GetIsValidProgressManager() const;
	bool GetIsValidWorldGenerator() const;

	UPROPERTY()
	TWeakObjectPtr<AWorldPlayerController> M_WorldPlayerController;

	UPROPERTY()
	TWeakObjectPtr<UWorldCampaignProgressManager> M_ProgressManager;

	UPROPERTY()
	TWeakObjectPtr<AGeneratorWorldCampaign> M_WorldGenerator;

	UPROPERTY()
	FWorldFreezeChainSnapshot M_Snapshot;

	// One actor per built relay slot; rebuilt on every redraw.
	UPROPERTY()
	TArray<TObjectPtr<AWorldFreezeRelay>> M_RelayMeshes;

	// Flies the frost shells; spawned with the first shot.
	UPROPERTY()
	TObjectPtr<AWorldFreezeRelayVolley> M_RelayVolley;

	FTimerHandle M_IdleVolleyTimerHandle;
};
