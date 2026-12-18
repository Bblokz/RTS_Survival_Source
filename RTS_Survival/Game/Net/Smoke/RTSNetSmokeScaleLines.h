// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class ARTSNetStateChannel;
class UNetConnection;
class UWorld;

/** One squad or vehicle of the scale drive of the net smoke test (RTSNetSmokeScaleDrive.h). */
struct FRTSNetSmokeScaleUnit
{
	TWeakObjectPtr<AActor> Actor;
	FTrainingOption Option;
	// Where it was spawned, and the middle and half size of the part of its block it is ordered about in.
	FVector Spot = FVector::ZeroVector;
	FVector AreaMiddle = FVector::ZeroVector;
	FVector2D AreaHalfSize = FVector2D::ZeroVector;
	int32 OwningPlayer = 0;
	double NextOrderSeconds = 0.0;
	int32 NumOrders = 0;
	int32 NumRefusedOrders = 0;
	bool bIsVehicle = false;
	// Of the block far from every camera.
	bool bIsFar = false;
	bool bWasSpawned = false;
};

/** What the scale drive counted since it started. */
struct FRTSNetSmokeScaleCounters
{
	int32 NumOrders = 0;
	int32 NumRefusedOrders = 0;
	int32 NumOrdersWithoutTarget = 0;
	int32 NumVolleys = 0;
	// 0 spawning, 1 marching, 2 halted.
	int32 Phase = 0;
};

/**
 * @brief The log lines of the scale drive: what the movement stream costs and how far the client's picture is
 * off with hundreds of units on the move. Reads only; nothing is judged here (compare_net_smoke_scale.py).
 * - SCALE (both sides, once a second): the host's units by class, block and whether its client can see them, and
 *   every byte counter of the channel and the connection; the client's puppets and its render delay.
 * - SCHED (host, once a second): the send budget and, per sender and per watched or unseen units, how long
 *   entries waited for room in the last second.
 * - COST (host, once a second): what the channel's tick cost the game thread per frame in the last second.
 * - STRACK (both sides, five times a second): where a sample of the units is (host) and is drawn (client), each
 *   with the host time it is for. Both sides pick the same sample from the unit's key alone.
 */
namespace RTSNetSmoke
{
	void LogScaleHostTotals(UWorld& World, const ARTSNetStateChannel& Channel, const UNetConnection* Connection,
	                        TConstArrayView<FRTSNetSmokeScaleUnit> Units, const FRTSNetSmokeScaleCounters& Counters,
	                        double NowSeconds);
	void LogScaleHostTracks(UWorld& World, const ARTSNetStateChannel& Channel,
	                        TConstArrayView<FRTSNetSmokeScaleUnit> Units, double NowSeconds);
	void LogScaleClientTotals(UWorld& World, const ARTSNetStateChannel& Channel, double NowSeconds);
	void LogScaleClientTracks(UWorld& World, const ARTSNetStateChannel& Channel, double NowSeconds);
	/**
	 * @brief Client: where its vehicles and puppets are.
	 * @return How many places were added.
	 */
	int32 GetScaleClientUnitPlaces(UWorld& World, const ARTSNetStateChannel& Channel, TArray<FVector>& OutPlaces);
}

#endif // RTS_WITH_MAP_TESTS
