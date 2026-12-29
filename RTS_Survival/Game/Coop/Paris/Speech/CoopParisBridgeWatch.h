// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class ATankMaster;
class UWorld;

/** Where vehicles cross the river. Without a light bridge on the map nobody is warned. */
struct FCoopParisBridges
{
	TOptional<FVector> Light;
	TArray<FVector> Heavy;

	/** @return Whether the way over the light bridge is clearly the shortest, so that a tank would be sent there. */
	bool GetLeadsOverLight(const FVector& From, const FVector& To) const;
};

/**
 * @brief Notices that a player sends a medium or heavy vehicle where only the cracked Concorde bridge leads. The vehicle finds
 * its way round by itself; the player only hears why it drives so far. Host only.
 */
class FCoopParisBridgeWatch
{
public:
	/** @return A bit for every player who gave such an order since the last call. Looks once a second. */
	uint8 Look(const UWorld& World, const FCoopParisBridges& Bridges, int64 Now);

private:
	bool GetIsNewOrder(const ATankMaster& Tank, const FVector& Goal);

	// The goal of every vehicle that drives, to tell a new order from the one of a moment ago.
	TMap<TWeakObjectPtr<const ATankMaster>, FVector> M_Goals;
	int64 M_LastLookAt = 0;
};
