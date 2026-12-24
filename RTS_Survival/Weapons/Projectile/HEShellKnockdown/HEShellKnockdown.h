// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UWorld;
enum class EWeaponShellType : uint8;

DECLARE_LOG_CATEGORY_EXTERN(LogRTSHEShellKnockdown, Log, All);

/** What one HE impact knocked over; tests read it. */
struct FHEShellKnockdownResult
{
	float RadiusCm = 0.f;
	int32 SoldiersReached = 0;
	int32 SoldiersKnockedDown = 0;
};

/**
 * @brief A high explosive shell of 75 mm or more knocks over the soldiers around its impact (UBehSquadKnockedDown),
 * in a radius that grows with the calibre (UHEShellKnockdownSettings). It deals no damage: the shell's own splash
 * does. Called by AProjectile next to its splash. See Docs/Units/Vehicles/VehicleDeathBlast.md.
 */
struct FHEShellKnockdown
{
	/**
	 * @param ShellType Only Shell_HE knocks soldiers over.
	 * @param CalibreMm The shell's calibre in mm.
	 * @return Knockdown radius in cm; 0 when this shell knocks nobody over.
	 */
	static float GetRadius(EWeaponShellType ShellType, int32 CalibreMm);

	/**
	 * @brief Shares the blast fall and suppression behaviour with explicitly sized ground charges.
	 * @param World The impact world.
	 * @param Impact Blast centre.
	 * @param RadiusCm Horizontal reach in centimetres.
	 * @param OwningPlayer Used to resolve hostility at detonation.
	 * @param bIncludeFriendlies Only shells can opt into friendly knockdown.
	 * @param bTrenchWallsShield Shells: soldiers behind a trench wall are not reached, see FTrenchBlastShield.
	 * @return Counts reached and thrown flat.
	 */
	static FHEShellKnockdownResult KnockDownInRadius(UWorld* World, const FVector& Impact, float RadiusCm,
	                                                 int32 OwningPlayer, bool bIncludeFriendlies,
	                                                 bool bTrenchWallsShield = false);

	/**
	 * @brief Knocks over the soldiers around a shell's impact.
	 * @param World The world the shell exploded in.
	 * @param Impact Where the shell exploded.
	 * @param ShellType The shell's type; only HE knocks over.
	 * @param CalibreMm The shell's calibre in mm.
	 * @param OwningPlayer The shooter; only soldiers hostile to him are knocked over (unless the settings say all).
	 * @return What the impact did.
	 */
	static FHEShellKnockdownResult KnockDown(UWorld* World, const FVector& Impact, EWeaponShellType ShellType,
	                                         int32 CalibreMm, int32 OwningPlayer);
};
