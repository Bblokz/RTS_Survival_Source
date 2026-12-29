// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class IShieldRailHQBay;

/** @brief What a right click on a bay of a rail HQ does with the selected units. Every other building is left alone. */
struct RTS_SURVIVAL_API FShieldRailHQBayOrders
{
	/**
	 * @brief Finds the bay of a building.
	 * @param Building What was clicked; may be null.
	 * @return Null for anything that is no bay, and on a client: there the click stays an ordinary order.
	 */
	static IShieldRailHQBay* FindBay(const AActor* Building);

	/** @return Whether the bay would take this unit now; the pointer shows it. */
	static bool GetWouldTake(const AActor* Building, const AActor* Unit);

	/**
	 * @brief Offers units to a bay.
	 * @param Building What was clicked.
	 * @param Units The selected units; a squad is its controller.
	 * @param OutRefusal Why the first refused one was refused; empty when every unit of the right kind went.
	 * @return The units that went. The others still need their ordinary order.
	 */
	static TArray<AActor*> SendUnits(const AActor* Building, const TArray<AActor*>& Units, FText& OutRefusal);
};
