// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailShells.h"

enum class EWeaponShellType : uint8;

/** @brief A gun that a loaded cart could go to. */
struct FShieldRailShellChoice
{
	// It can fire the kind on the cart and fires no special shells now.
	bool bWantsShells = false;
	// Another cart is on its way to it.
	bool bIsTaken = false;
	bool bHasWay = false;
	// A heavy gun that could use the shells, but its own car is bringing a load just now.
	bool bWantsSoon = false;
	// A heavy gun with a dead end of its own.
	bool bIsHeavy = false;
	// To the nearest enemy; unset while none is known.
	TOptional<double> DistanceToEnemy;
	double DistanceToCart = 0.0;
};

/** The decisions of the sunken magazine and its carts, without anything of the world. */
namespace ShieldRailShellRules
{
	/** @return The kind of shell that a gun fires with these on board; unset when it cannot use them. */
	TOptional<EWeaponShellType> FindShellType(EShieldRailShellKind Kind, EWeaponShellType Usual);
	/** @return How many shots the special shells last: one magazine, within the limits of the settings. */
	int32 GetSalvoShots(int32 MagazineSize);
	/** @return The gun to go to: near enemies first, a heavy gun before others; INDEX_NONE without one. */
	int32 FindBest(const TArray<FShieldRailShellChoice>& Choices);
	/** @return Whether a full cart waits for a heavy gun and does not go to the best gun yet. */
	bool GetShouldWait(const TArray<FShieldRailShellChoice>& Choices, int32 Best, double WaitedSeconds);
}

/** @brief Counts the shots of a salvo from the rounds that are left in the magazine of a weapon. */
struct FShieldRailSalvo
{
	int32 ShotsLeft = 0;
	int32 LastRounds = 0;

	/** @return Whether the salvo is over. A reload counts as no shot. */
	bool Count(int32 Rounds);
};
