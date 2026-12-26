// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Which weapon of a unit the description panel shows. While the player keeps hovering, every weapon gets its turn;
 * each hover starts at the main weapon. No widgets in here, so the timing can be tested on its own.
 */
struct FUnitDescriptionWeaponCycle
{
	// From one switch to the next.
	static constexpr float SwitchIntervalSeconds = 4.f;
	// Short, because the player sees it often.
	static constexpr float FadeSeconds = 0.12f;

	void Start(const int32 InWeaponCount)
	{
		M_WeaponCount = InWeaponCount;
		M_ShownWeapon = 0;
		M_PreviousWeapon = 0;
		M_SecondsSinceSwitch = 0.f;
		bM_IsFading = false;
	}

	/**
	 * @brief Moves the clock on.
	 * @param DeltaSeconds Real time, so it also runs while the game is paused.
	 * @return Whether the panel has to be redrawn: during a fade and on its last step.
	 */
	bool Advance(const float DeltaSeconds)
	{
		if (M_WeaponCount < 2)
		{
			return false;
		}
		M_SecondsSinceSwitch += DeltaSeconds;
		if (M_SecondsSinceSwitch >= SwitchIntervalSeconds)
		{
			M_PreviousWeapon = M_ShownWeapon;
			M_ShownWeapon = (M_ShownWeapon + 1) % M_WeaponCount;
			// A long hitch switches once, it does not skip weapons.
			M_SecondsSinceSwitch = FMath::Fmod(M_SecondsSinceSwitch, SwitchIntervalSeconds);
			bM_IsFading = true;
		}
		const bool bNeedsRedraw = bM_IsFading;
		bM_IsFading = bM_IsFading && M_SecondsSinceSwitch < FadeSeconds;
		return bNeedsRedraw;
	}

	int32 GetShownWeapon() const { return M_ShownWeapon; }
	int32 GetPreviousWeapon() const { return M_PreviousWeapon; }

	/** @return 0 at the switch, 1 when the new weapon is fully shown. */
	float GetFadeAlpha() const
	{
		return bM_IsFading ? FMath::Clamp(M_SecondsSinceSwitch / FadeSeconds, 0.f, 1.f) : 1.f;
	}

private:
	int32 M_WeaponCount = 0;
	int32 M_ShownWeapon = 0;
	int32 M_PreviousWeapon = 0;
	float M_SecondsSinceSwitch = 0.f;
	bool bM_IsFading = false;
};
