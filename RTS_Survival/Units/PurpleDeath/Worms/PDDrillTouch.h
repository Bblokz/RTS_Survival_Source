// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Whether the mouth of a drilling worm has hold of its prey. The head goes round with the thread, so the mouth rubs over
 * the plate for only a part of every turn; in between it still counts as touching.
 */
class RTS_SURVIVAL_API FPDDrillTouch
{
public:
	// So near is the mouth when its teeth are in the plate.
	static constexpr float TouchCm = 50.f;
	// The far side of its turn. A mouth that is farther off goes back to bore again.
	static constexpr float FarthestCm = 170.f;

	/** For other prey, or when it stops drilling. */
	void Restart();
	/**
	 * @brief A soldier stands inside the ring that the mouth goes round in, so it is the head that grinds him.
	 * @param Neck Where the head begins.
	 * @param Mouth Its other end.
	 * @param Middle Of the soldier, who stands upright.
	 * @param HalfHeightCm Half his height.
	 * @param RadiusCm How thick he is.
	 * @return From the head to the soldier, 0 when they touch.
	 */
	static float GetGapToSoldier(const FVector& Neck, const FVector& Mouth, const FVector& Middle, float HalfHeightCm, float RadiusCm);

	/** @param GapCm From the mouth to the surface of the prey now. */
	void Update(float GapCm, float Seconds);
	bool GetTouches() const { return bM_Touches; }

private:
	bool bM_Touches = false;
	float M_SecondsAway = 0.f;
};
