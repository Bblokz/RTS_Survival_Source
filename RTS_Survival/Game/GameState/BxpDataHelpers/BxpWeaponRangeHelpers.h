// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"

class ABuildingExpansion;
class ACPPTurretsMaster;

/** How far the longest-range weapon of a unit or planned building reaches, for its range ring on the ground. */
struct FLongestWeaponRange
{
	// In cm; 0 for no weapon.
	float Range = 0.0f;
	// Half-angle in degrees around the front; 0 for a gun that turns all the way round.
	float TurretYawLimit = 0.0f;

	bool GetHasWeapon() const { return Range > 0.0f; }
};

/**
 * Turrets get their weapons in the BeginPlay of their Blueprint, so a class that is not spawned cannot tell its
 * weapons. An expansion that is still being placed is therefore looked up in a table; a new armed expansion that the
 * player can place needs a row in BxpWeaponRangeHelpers.cpp.
 */
namespace BxpWeaponRange
{
	/**
	 * @brief The range the longest weapon of this expansion type will have once this player has built it.
	 * @param WorldContextObject Gives access to the game state, which holds the player's weapon data with its upgrades.
	 * @param OwningPlayer The player who would build it.
	 * @param BxpType The expansion that is being placed.
	 * @param OutLongestRange Without a weapon when this returns false.
	 * @return False for an unarmed expansion.
	 */
	bool TryGetLongestRangeOfType(
		const UObject* WorldContextObject,
		const int32 OwningPlayer,
		const EBuildingExpansionType BxpType,
		FLongestWeaponRange& OutLongestRange);

	/** @brief Raises the range to that of the turret's longest weapon; on a tie the weapon with a yaw limit wins. */
	void AddWeaponsOfTurret(ACPPTurretsMaster& Turret, FLongestWeaponRange& InOutLongestRange);

	/** @return The longest weapon range of a spawned expansion as its weapons report it now. */
	FLongestWeaponRange GetLongestRangeOfExpansion(const ABuildingExpansion& BuildingExpansion);
}
