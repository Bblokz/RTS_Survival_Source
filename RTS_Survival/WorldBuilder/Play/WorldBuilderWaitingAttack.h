// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** What units can be told to do. */
enum class EWorldBuilderUnitOrder : uint8
{
	Attack,
	Retreat,
	DigIn
};

/** Units that an action of a trigger has brought, or that are still on their way. */
struct FWorldBuilderSentUnits
{
	// Of the force, or a number of their own for units that belong to none; UWorldBuilderMissionSubsystem lists units by it.
	int32 Key = INDEX_NONE;
	// Units of the same force that came before these.
	int32 FirstUnit = 0;
	bool bIsEnemy = true;
	// When it makes no sense any longer to wait for the first one, in seconds of the match.
	double GiveUpSeconds = TNumericLimits<double>::Max();
};

/**
 * @brief An attack or other order of units that are not all on the map yet. It is looked at again and again, and tells which of them can
 * take the order now: soldiers load after their squad, and a force can come in several drops.
 */
class FWorldBuilderWaitingAttack
{
public:
	// How long after the first unit the others may come. Shorter than the shortest time between two arrivals of a force.
	static constexpr double LastUnitSeconds = 20.0;
	// Two looks after a unit is ready it has got the orders that belong to its arrival, and these come on top.
	static constexpr int32 LooksUntilOrder = 3;

	FWorldBuilderWaitingAttack(const FWorldBuilderSentUnits& Units, const FVector2D& Place,
	                           const EWorldBuilderUnitOrder Order = EWorldBuilderUnitOrder::Attack)
		: M_Units(Units)
		, M_Place(Place)
		, M_Order(Order)
	{
	}

	/**
	 * @param IsReady For each of the units that have come so far, in their order: whether it can take an order.
	 * @param Seconds Time of the match.
	 * @return The places in that list of those that get the order now; each comes once.
	 */
	TArray<int32> Look(const TArray<bool>& IsReady, double Seconds);

	const FWorldBuilderSentUnits& GetUnits() const { return M_Units; }
	const FVector2D& GetPlace() const { return M_Place; }
	EWorldBuilderUnitOrder GetOrder() const { return M_Order; }
	/** @return Whether nobody else gets the order. */
	bool GetIsOver() const { return bM_IsOver; }

private:
	FWorldBuilderSentUnits M_Units;
	FVector2D M_Place;
	EWorldBuilderUnitOrder M_Order;
	// Unset until the first unit is there.
	TOptional<double> M_EndSeconds;
	// By place in the list of units: how often each was ready.
	TArray<int32> M_ReadyLooks;
	bool bM_IsOver = false;
};
