// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class UPrimitiveComponent;
class UWorld;
struct FCoopParisYardSite;

/** What stands on the ground of a building that wants to rise. */
struct FCoopParisYardHindrance
{
	// Empty when the ground is free.
	FString Names;
	// Squads and vehicles in the way, which can drive off.
	TArray<TWeakObjectPtr<AActor>> Units;
	// Something is there that does not leave by itself: a building, a house, a wreck.
	bool bIsSolid = false;

	bool GetIsFree() const { return Names.IsEmpty(); }
};

/**
 * @brief Clears the place of a building in the Soviet base. Fresh squads wait in front of their barracks, which is the ground
 * of the factory; a player's units step aside when he builds, so these do too.
 */
class FCoopParisYardClearing
{
public:
	/** @param Box The box that keeps the place free, which must not count. */
	static FCoopParisYardHindrance Find(const UWorld& World, const FCoopParisYardSite& Site, const AActor* Box);

	/**
	 * @brief Orders idle units off the place. Whoever drives, fights or harvests leaves by himself.
	 * @return How many got an order.
	 */
	static int32 SendOff(const UWorld& World, const FCoopParisYardSite& Site, const FCoopParisYardHindrance& Hindrance, int32 Player);

	/**
	 * @return Whether this only closes ground for the navigation. An unpacked headquarters lies in such a box, which is much
	 * larger than its walls; beside the walls there is room for a building.
	 */
	static bool GetIsNavigationOnly(const UPrimitiveComponent& Component);

	/**
	 * @return Walls and box of the player's unpacked headquarters in the world, for the log; empty until it has unpacked. The
	 * Blueprint sets both only in play, so the test of the places takes its numbers from here.
	 */
	static FString DescribeHeadquarters(const UWorld& World, int32 Player);

private:
	/** @return Open ground beside the place, nearest to the unit and off every other place of the base. */
	static TOptional<FVector> FindGroundBeside(const UWorld& World, const FCoopParisYardSite& Site, const FVector& From);
};
