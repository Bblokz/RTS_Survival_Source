// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class ANavigationData;
class UNavigationSystemV1;
class UWorld;

/**
 * @brief Ground on which the mission may set down a unit. Ruined houses are closed to units: whoever stands inside one never
 * gets out, so the whole unit needs walkable ground and a way from there to where it is going.
 */
class FCoopParisSetDown
{
public:
	/**
	 * @param World The match on the host.
	 * @param bIsOnFoot A squad needs room for all its soldiers, a vehicle a way as wide as itself.
	 * @param Goal Where the unit goes next, or another place that it must be able to reach.
	 */
	FCoopParisSetDown(const UWorld& World, bool bIsOnFoot, const FVector& Goal);

	/** @return The ground at this place, unset when a unit cannot stand there or cannot leave. */
	TOptional<FVector> Check(const FVector& Place);

	/** @return The nearest good ground, unset when there is none within a short walk. */
	TOptional<FVector> Find(const FVector& Wanted);

	/** @return How many of the places of a unit around this one are not walkable. */
	int32 CountClosedPlaces(const FVector& Place, double RadiusCm) const;

	/** @return Whether a way leads all the way to the goal. */
	bool GetHasWay(const FVector& From) const;

	/**
	 * @brief The order of the search alone, without a world.
	 * @param CheckPlace Gives the ground at a place, or nothing.
	 */
	static TOptional<FVector> Choose(const FVector& Wanted, TFunctionRef<TOptional<FVector>(const FVector&)> CheckPlace);

private:
	bool GetIsValidGround() const;
	bool Project(const FVector& Place, const FVector& Extent, FVector& OutGround) const;

	TWeakObjectPtr<const UWorld> M_World;
	TWeakObjectPtr<const UNavigationSystemV1> M_Navigation;
	TWeakObjectPtr<const ANavigationData> M_Ground;
	// Unset where the goal itself is closed ground.
	TOptional<FVector> M_Goal;
	double M_RoomCm = 0.0;
	// A long search for a way that does not exist costs too much to repeat for every place.
	int32 M_WaysLeft = 0;
};
