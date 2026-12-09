// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldFreezeChainRules.h"

namespace WorldFreezeChainRouteSearch
{
	struct FNeighbor
	{
		FGuid AnchorKey;
		float RoadLength = 0.f;
	};

	void AddNeighbor(TMap<FGuid, TArray<FNeighbor>>& InOutNeighborsByKey, const FGuid& FromKey, const FGuid& ToKey,
	                 const float RoadLength)
	{
		FNeighbor Neighbor;
		Neighbor.AnchorKey = ToKey;
		Neighbor.RoadLength = RoadLength;
		InOutNeighborsByKey.FindOrAdd(FromKey).Add(Neighbor);
	}

	/** @return The unvisited place with the shortest known distance; invalid when none is left. */
	FGuid TakeNearestOpenPlace(const TMap<FGuid, float>& DistanceByKey, const TSet<FGuid>& VisitedKeys)
	{
		FGuid NearestKey;
		float NearestDistance = TNumericLimits<float>::Max();
		for (const TPair<FGuid, float>& DistancePair : DistanceByKey)
		{
			// Ties are broken by key so the same map always gives the same route.
			const bool bIsNearer = DistancePair.Value < NearestDistance
				|| (DistancePair.Value == NearestDistance && DistancePair.Key < NearestKey);
			if (not VisitedKeys.Contains(DistancePair.Key) && bIsNearer)
			{
				NearestKey = DistancePair.Key;
				NearestDistance = DistancePair.Value;
			}
		}
		return NearestKey;
	}
}

void WorldFreezeChainRules::BuildChainRoute(const TArray<FWorldFreezeChainRoad>& Roads, const FGuid& EngineAnchorKey,
                                            const FGuid& PlayerHQAnchorKey, TArray<FGuid>& OutRoute)
{
	using namespace WorldFreezeChainRouteSearch;
	OutRoute.Reset();
	if (not EngineAnchorKey.IsValid() || not PlayerHQAnchorKey.IsValid())
	{
		return;
	}

	TMap<FGuid, TArray<FNeighbor>> NeighborsByKey;
	for (const FWorldFreezeChainRoad& Road : Roads)
	{
		const float RoadLength = FVector2D::Distance(Road.LocationA, Road.LocationB);
		AddNeighbor(NeighborsByKey, Road.AnchorKeyA, Road.AnchorKeyB, RoadLength);
		AddNeighbor(NeighborsByKey, Road.AnchorKeyB, Road.AnchorKeyA, RoadLength);
	}

	// Dijkstra over a few dozen places: a linear scan for the nearest open place is enough.
	TMap<FGuid, float> DistanceByKey;
	TMap<FGuid, FGuid> PreviousByKey;
	TSet<FGuid> VisitedKeys;
	DistanceByKey.Add(EngineAnchorKey, 0.f);
	for (FGuid CurrentKey = EngineAnchorKey; CurrentKey.IsValid();
	     CurrentKey = TakeNearestOpenPlace(DistanceByKey, VisitedKeys))
	{
		VisitedKeys.Add(CurrentKey);
		if (CurrentKey == PlayerHQAnchorKey)
		{
			break;
		}

		const float CurrentDistance = DistanceByKey.FindRef(CurrentKey);
		const TArray<FNeighbor>* const Neighbors = NeighborsByKey.Find(CurrentKey);
		for (int32 NeighborIndex = 0; Neighbors != nullptr && NeighborIndex < Neighbors->Num(); ++NeighborIndex)
		{
			const FNeighbor& Neighbor = (*Neighbors)[NeighborIndex];
			const float NewDistance = CurrentDistance + Neighbor.RoadLength;
			const float* const KnownDistance = DistanceByKey.Find(Neighbor.AnchorKey);
			if (not VisitedKeys.Contains(Neighbor.AnchorKey) && (KnownDistance == nullptr || NewDistance < *KnownDistance))
			{
				DistanceByKey.Add(Neighbor.AnchorKey, NewDistance);
				PreviousByKey.Add(Neighbor.AnchorKey, CurrentKey);
			}
		}
	}

	if (not VisitedKeys.Contains(PlayerHQAnchorKey))
	{
		return;
	}

	for (FGuid RouteKey = PlayerHQAnchorKey; RouteKey.IsValid(); RouteKey = PreviousByKey.FindRef(RouteKey))
	{
		OutRoute.Insert(RouteKey, 0);
	}
}

int32 WorldFreezeChainRules::GetRelaySlotCount(const int32 RoutePlaceCount)
{
	return FMath::Max(0, RoutePlaceCount - 1);
}

int32 WorldFreezeChainRules::GetRelaysBuilt(const int32 RelaySlotCount, const int32 FreezePointsPaid,
                                            const int32 FreezePointsForAllStages)
{
	if (RelaySlotCount <= 0 || FreezePointsForAllStages <= 0)
	{
		return 0;
	}

	const int32 ClampedPoints = FMath::Clamp(FreezePointsPaid, 0, FreezePointsForAllStages);
	// Whole relays only, in integers, so a saved campaign always gives the same count.
	return static_cast<int32>(static_cast<int64>(RelaySlotCount) * ClampedPoints / FreezePointsForAllStages);
}

int32 WorldFreezeChainRules::GetWorkingRelayCount(const int32 RelaysBuilt, const int32 DestroyedRelaySlot)
{
	const int32 SafeRelaysBuilt = FMath::Max(0, RelaysBuilt);
	if (DestroyedRelaySlot < 0)
	{
		return SafeRelaysBuilt;
	}

	return FMath::Min(SafeRelaysBuilt, DestroyedRelaySlot);
}

FWorldFreezeChainPayment WorldFreezeChainRules::PayRebuildFirst(const int32 FreezePoints, const int32 RebuildDebt)
{
	const int32 SafePoints = FMath::Max(0, FreezePoints);
	const int32 SafeDebt = FMath::Max(0, RebuildDebt);
	const int32 PointsToRebuild = FMath::Min(SafePoints, SafeDebt);
	FWorldFreezeChainPayment Payment;
	Payment.PointsToFreeze = SafePoints - PointsToRebuild;
	Payment.RebuildDebtAfter = SafeDebt - PointsToRebuild;
	return Payment;
}

bool WorldFreezeChainRules::GetIsLocationFrozen(const FVector2D& Location, const TArray<FVector2D>& RouteLocations,
                                                const int32 WorkingRelayCount, const float CorridorHalfWidth)
{
	const int32 FrozenRoadCount = FMath::Min(WorkingRelayCount, GetRelaySlotCount(RouteLocations.Num()));
	const float HalfWidthSquared = FMath::Square(FMath::Max(0.f, CorridorHalfWidth));
	for (int32 RoadIndex = 0; RoadIndex < FrozenRoadCount; ++RoadIndex)
	{
		const FVector2D NearestOnRoad = FMath::ClosestPointOnSegment2D(
			Location, RouteLocations[RoadIndex], RouteLocations[RoadIndex + 1]);
		if (FVector2D::DistSquared(Location, NearestOnRoad) <= HalfWidthSquared)
		{
			return true;
		}
	}
	return false;
}

void WorldFreezeChainRules::GatherHeldAnchors(const TArray<FWorldFreezeChainRoad>& Roads, const FGuid& PlayerHQAnchorKey,
                                              const TSet<FGuid>& EnemyHeldAnchorKeys, TSet<FGuid>& OutHeldAnchorKeys)
{
	OutHeldAnchorKeys.Reset();
	if (not PlayerHQAnchorKey.IsValid())
	{
		return;
	}

	TMap<FGuid, TArray<FGuid>> NeighborsByKey;
	for (const FWorldFreezeChainRoad& Road : Roads)
	{
		NeighborsByKey.FindOrAdd(Road.AnchorKeyA).Add(Road.AnchorKeyB);
		NeighborsByKey.FindOrAdd(Road.AnchorKeyB).Add(Road.AnchorKeyA);
	}

	// Flood from the HQ; a place the enemy holds is not entered, so nothing behind it counts either.
	TArray<FGuid> OpenKeys = {PlayerHQAnchorKey};
	OutHeldAnchorKeys.Add(PlayerHQAnchorKey);
	while (OpenKeys.Num() > 0)
	{
		const FGuid CurrentKey = OpenKeys.Pop(EAllowShrinking::No);
		const TArray<FGuid>* const Neighbors = NeighborsByKey.Find(CurrentKey);
		for (int32 NeighborIndex = 0; Neighbors != nullptr && NeighborIndex < Neighbors->Num(); ++NeighborIndex)
		{
			const FGuid& NeighborKey = (*Neighbors)[NeighborIndex];
			if (EnemyHeldAnchorKeys.Contains(NeighborKey) || OutHeldAnchorKeys.Contains(NeighborKey))
			{
				continue;
			}

			OutHeldAnchorKeys.Add(NeighborKey);
			OpenKeys.Add(NeighborKey);
		}
	}
}

bool WorldFreezeChainRules::GetIsRelayInReach(const TArray<FGuid>& RouteAnchorKeys, const int32 RelaySlot,
                                              const TSet<FGuid>& HeldAnchorKeys)
{
	if (not RouteAnchorKeys.IsValidIndex(RelaySlot) || not RouteAnchorKeys.IsValidIndex(RelaySlot + 1))
	{
		return false;
	}

	return HeldAnchorKeys.Contains(RouteAnchorKeys[RelaySlot]) || HeldAnchorKeys.Contains(RouteAnchorKeys[RelaySlot + 1]);
}

bool WorldFreezeChainRules::GetCanDestroyRelay(const int32 RelaySlot, const int32 WorkingRelayCount)
{
	return RelaySlot >= 0 && RelaySlot < WorkingRelayCount;
}

EWorldRelayAttackState WorldFreezeChainRules::GetRelayAttackState(const int32 RelaySlot, const int32 RelaysBuilt,
                                                                  const int32 DestroyedRelaySlot, const bool bIsInReach)
{
	if (RelaySlot < 0 || RelaySlot >= RelaysBuilt)
	{
		return EWorldRelayAttackState::NotBuilt;
	}

	if (RelaySlot == DestroyedRelaySlot)
	{
		return EWorldRelayAttackState::Destroyed;
	}

	if (not GetCanDestroyRelay(RelaySlot, GetWorkingRelayCount(RelaysBuilt, DestroyedRelaySlot)))
	{
		return EWorldRelayAttackState::CutOff;
	}

	return bIsInReach ? EWorldRelayAttackState::CanAttack : EWorldRelayAttackState::OutOfReach;
}
