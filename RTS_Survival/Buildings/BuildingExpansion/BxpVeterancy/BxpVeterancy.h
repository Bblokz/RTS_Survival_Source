// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FExperienceLevel;
enum class EBuildingExpansionType : uint8;

// How much a weapon pit or bunker must fight to gain veterancy, and what it pays the unit that destroys it.
enum class EBxpVeterancyClass : uint8
{
	// Not a fighting expansion (factory add-ons, storage): no veterancy, worth no experience.
	None,
	// Infantry-killing pits and small rocket teams: MG nests, mortars, Panzerschreck, Püppchen, DShK, sniper.
	Light,
	// Anti-tank and light flak guns.
	Medium,
	// Heavy flak, howitzers and the big bunkers.
	Heavy
};

/**
 * @brief Veterancy for weapon pits and bunkers (ABuildingExpansion): which expansion types fight, the experience their
 * three levels need (about 1.5x the first three levels of the matching tank class) and what they are worth.
 * The numbers are placeholders until the owner balances them.
 */
namespace FBxpVeterancy
{
	/**
	 * @brief Light, medium or heavy for every listed fighting expansion; None for the rest.
	 * @param BxpType The expansion type.
	 * @return None when the type is not a listed defense; ABuildingExpansion treats an unlisted armed one as Medium.
	 */
	EBxpVeterancyClass GetVeterancyClass(const EBuildingExpansionType BxpType);

	/** @return The three cumulative experience levels of the class; empty for None. */
	TArray<FExperienceLevel> GetExperienceLevels(const EBxpVeterancyClass VeterancyClass);

	/** @return The experience the unit that destroys a defense of this class receives; 0 for None. */
	int32 GetExperienceWorth(const EBxpVeterancyClass VeterancyClass);
}
