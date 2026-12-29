// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
enum class EAbilityID : uint8;

DECLARE_LOG_CATEGORY_EXTERN(LogRTSBarrage, Log, All);

/**
 * @brief Names the place that ends a team weapon's barrage order, for tests that ask why a barrage stopped early.
 * Every line is Verbose: silent in normal play until a test calls SwitchOn. It never changes the order itself.
 */
struct FTeamWeaponBarrageLog
{
	static void SwitchOn();
	static bool GetIsOn();

	/** @brief Writes a line when the unit is a team weapon crew whose active order is a barrage. */
	static void Ends(const AActor* Unit, const EAbilityID ActiveCommand, const TCHAR* Place);

	/** @brief Writes a line about a crew's barrage whatever its active order is. */
	static void Note(const AActor* Unit, const TCHAR* Text);
};
