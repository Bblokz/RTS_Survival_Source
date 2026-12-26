// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "AI/Navigation/NavQueryFilter.h"

class ANavigationData;
class ASquadUnit;
class UNavigationSystemV1;

/** @brief Finds the place for a soldier who stands off the navmesh: beside a mate of his squad, or else the nearest to the squad. */
class FSquadUnitPlaceNearMates
{
public:
	// Whether his order can start at this place, given as feet on the navmesh; the second value asks for the whole way to the goal.
	using FCanStartFrom = TFunctionRef<bool(const FVector& Feet, bool bWholeWay)>;

	/**
	 * @param Soldier Who has to be placed.
	 * @param Squad All soldiers of his squad; entries may be invalid.
	 * @param Navigation Navigation system of his world.
	 * @param NavData The navmesh of infantry; the default one may belong to vehicles.
	 * @param Filter What infantry may walk on.
	 */
	FSquadUnitPlaceNearMates(const ASquadUnit& Soldier, const TArray<ASquadUnit*>& Squad, const UNavigationSystemV1& Navigation,
	                         const ANavigationData& NavData, const FSharedConstNavQueryFilter& Filter);

	/**
	 * @param CanStartFrom Asked only for free places, because it searches a path.
	 * @param OutFeet The place, on the navmesh.
	 * @param OutReason What the place was chosen by, for the log.
	 * @return False when there is no free place from which the order can start.
	 */
	bool Find(FCanStartFrom CanStartFrom, FVector& OutFeet, FString& OutReason);

private:
	struct FMate
	{
		FVector Feet = FVector::ZeroVector;
		FVector Forward = FVector::ForwardVector;
		bool bIsWalking = false;
		double DistanceCm = 0.0;
		FString Name;
	};

	TArray<FMate> CollectMates() const;
	bool FindBesideMate(const FMate& Mate, FCanStartFrom CanStartFrom, FVector& OutFeet);
	bool FindNearSquad(FCanStartFrom CanStartFrom, bool bWholeWay, FVector& OutFeet);
	bool Project(const FVector& Place, const FVector& Extent, FVector& OutFeet) const;
	/** @brief Nothing solid, no vehicle and no other soldier there. A soldier's own capsule ignores the last two. */
	bool GetIsFree(const FVector& Feet) const;

	const ASquadUnit& M_Soldier;
	const TArray<ASquadUnit*>& M_Squad;
	const UNavigationSystemV1& M_Navigation;
	const ANavigationData& M_NavData;
	FSharedConstNavQueryFilter M_Filter;
	int32 M_PathSearches = 0;
};
