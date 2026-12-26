// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"

/** What stands in the Soviet base at one look. */
struct FCoopParisYardSeen
{
	// Living buildings of every type, also those still under construction.
	TMap<EBuildingExpansionType, int32> Counts;
	// Buildings of the base queue that the planner has begun since the last look.
	TArray<EBuildingExpansionType> Started;
	// A building of the base, other than a gun position, is under construction.
	bool bIsPlannerBuilding = false;
	int32 Points = 0;
	double Now = 0.0;
};

/**
 * @brief Tells for which buildings the planner of the skirmish AI finds no room, from outside, because it says so only in its
 * log. It always takes the first missing building of its order and leaves one out only for a while after its search has
 * failed. So a building stands no chance when a later one is begun first, or when nothing is begun for long although every
 * missing building up to it could be paid.
 */
class FCoopParisYardWatch
{
public:
	/**
	 * @param Order Build order of the planner; a type that it wants twice is in it twice.
	 * @param Prices Building points of the types that matter here.
	 */
	void Start(const TArray<EBuildingExpansionType>& Order, const TMap<EBuildingExpansionType, int32>& Prices);

	void Look(const FCoopParisYardSeen& Seen);

	/** @return Whether this building is missing and the planner has found no room for it. */
	bool GetIsRefused(EBuildingExpansionType Type) const { return M_Refused.Contains(Type); }

private:
	void ReadStarted(const FCoopParisYardSeen& Seen);
	void ReadStandstill(const FCoopParisYardSeen& Seen);

	TArray<EBuildingExpansionType> M_Order;
	TMap<EBuildingExpansionType, int32> M_Prices;
	TMap<EBuildingExpansionType, int32> M_LastCounts;
	TSet<EBuildingExpansionType> M_Refused;
	// Since when the planner could have begun this building.
	TMap<EBuildingExpansionType, double> M_AffordableSince;
	bool bM_HasLooked = false;
};
