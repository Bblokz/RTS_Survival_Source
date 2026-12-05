// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief One road of the campaign map as the freeze chain sees it: two places and where they are.
 */
struct RTS_SURVIVAL_API FWorldFreezeChainRoad
{
	FGuid AnchorKeyA;
	FGuid AnchorKeyB;
	FVector2D LocationA = FVector2D::ZeroVector;
	FVector2D LocationB = FVector2D::ZeroVector;
};

/**
 * @brief What paying freeze points does while a relay lies destroyed: the rebuild is paid first.
 */
struct RTS_SURVIVAL_API FWorldFreezeChainPayment
{
	// Points that still advance the freeze stages.
	int32 PointsToFreeze = 0;

	// Rebuild debt left after this payment; the destroyed relay stands again at 0.
	int32 RebuildDebtAfter = 0;
};

/**
 * @brief Pure rules of the freeze relay chain (design: WorldMapCampaignDesign.md, "Freeze relay chain").
 * The enemy builds relays along the shortest road route from the freeze engine to the player's HQ, one on every road
 * of that route, counted from the engine. The ground along the route is frozen up to the last working relay. A
 * destroyed relay thaws everything beyond it until the enemy has paid to rebuild it. No world access, so the rules are
 * covered by automation tests (RTS.WorldCampaign.FreezeChain).
 */
namespace WorldFreezeChainRules
{
	/**
	 * @brief The places the chain passes, from the freeze engine to the player's HQ, along the shortest roads.
	 * @param Roads Every road of the map.
	 * @param EngineAnchorKey Place of the freeze engine (the enemy HQ).
	 * @param PlayerHQAnchorKey Place the chain grows toward.
	 * @param OutRoute Receives the anchor keys in order, engine first; empty when no road route exists.
	 */
	RTS_SURVIVAL_API void BuildChainRoute(const TArray<FWorldFreezeChainRoad>& Roads, const FGuid& EngineAnchorKey,
	                                      const FGuid& PlayerHQAnchorKey, TArray<FGuid>& OutRoute);

	/** @return Number of relay slots of a route: one on every road between two places of the route. */
	RTS_SURVIVAL_API int32 GetRelaySlotCount(int32 RoutePlaceCount);

	/**
	 * @brief How many relays the enemy has built for the freeze points it paid so far; the chain reaches the player's
	 * HQ exactly when the last freeze stage is paid.
	 * @param RelaySlotCount Slots of the route.
	 * @param FreezePointsPaid Points paid into the freeze over the whole campaign.
	 * @param FreezePointsForAllStages Sum of the stage costs.
	 * @return 0 to RelaySlotCount.
	 */
	RTS_SURVIVAL_API int32 GetRelaysBuilt(int32 RelaySlotCount, int32 FreezePointsPaid, int32 FreezePointsForAllStages);

	/**
	 * @brief How many relays work, counted from the engine: the chain stops at the first destroyed relay.
	 * @param RelaysBuilt Relays built so far.
	 * @param DestroyedRelaySlot Slot of the destroyed relay, or INDEX_NONE when the chain is whole.
	 * @return Number of working relays; the ground of exactly these slots is frozen.
	 */
	RTS_SURVIVAL_API int32 GetWorkingRelayCount(int32 RelaysBuilt, int32 DestroyedRelaySlot);

	/**
	 * @brief Splits a freeze payment: a destroyed relay is rebuilt before the freeze advances again.
	 * @param FreezePoints Points the enemy pays this turn.
	 * @param RebuildDebt Points still owed for the destroyed relay; 0 when the chain is whole.
	 * @return What is left for the freeze and the debt that remains.
	 */
	RTS_SURVIVAL_API FWorldFreezeChainPayment PayRebuildFirst(int32 FreezePoints, int32 RebuildDebt);

	/**
	 * @brief Whether a place lies in frozen ground: within the corridor's half width of a road that carries a
	 * working relay.
	 * @param Location Place on the map plane.
	 * @param RouteLocations Locations of the route's places, engine first.
	 * @param WorkingRelayCount From GetWorkingRelayCount.
	 * @param CorridorHalfWidth Half the width of the frozen corridor along the road.
	 * @return true when a mission fought there gives the Soviets the freeze strike.
	 */
	RTS_SURVIVAL_API bool GetIsLocationFrozen(const FVector2D& Location, const TArray<FVector2D>& RouteLocations,
	                                          int32 WorkingRelayCount, float CorridorHalfWidth);
}
