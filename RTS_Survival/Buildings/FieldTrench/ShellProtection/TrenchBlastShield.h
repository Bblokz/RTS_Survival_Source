// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class ASquadUnit;

/**
 * @brief Whether the wall of a trench is between a soldier and an explosion. Ask it for blasts trenches protect against
 * (shells, see EAoeTrenchCover); settings in UFieldTrenchShellProtectionSettings.
 * See Docs/Environment/FieldTrenchShellProtection.md.
 */
struct RTS_SURVIVAL_API FTrenchBlastShield
{
	/**
	 * @param Soldier Shielded only while he holds a trench spot, not while he walks through the trench.
	 * @param Epicenter Where the shell burst; in the channel with him or above it nothing shields him.
	 */
	static bool GetIsShielded(const ASquadUnit& Soldier, const FVector& Epicenter);

	/** @return Share of the splash the soldier takes: 1 when he is not shielded, else by whether he is ducked. */
	static float GetSplashDamageMlt(const ASquadUnit& Soldier, const FVector& Epicenter);
};
