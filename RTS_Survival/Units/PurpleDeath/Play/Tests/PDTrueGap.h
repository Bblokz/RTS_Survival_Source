// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * Distances for the tests of the Purple Death's units that have to touch. Asked with growing balls and without anything of
 * PDReach, so that a unit that reads its distance too far shows.
 */
namespace PDTrueGap
{
	// Nothing further away is measured.
	constexpr float FurthestCm = 1500.f;

	/**
	 * @param Target Soldier, vehicle or building.
	 * @param From Where to measure from.
	 * @param Channel Only parts that block this trace channel count.
	 * @return Distance in cm to the nearest surface, at most FurthestCm.
	 */
	float Find(const AActor& Target, const FVector& From, ECollisionChannel Channel);

	/** What one creature may do from where it stands. */
	struct FStand
	{
		// From its body, or from the front of its hull if it faced the target; can be below 0.
		float GapCm = FurthestCm;
		// At which gap it starts its work; 0 for a creature that does not have to touch.
		float ReachCm = 0.f;

		bool GetIsInReach() const { return ReachCm > 0.f && GapCm <= ReachCm; }
	};

	/**
	 * @return How long a creature may stand in reach before it has hurt its victim: turning its bow, the warning of a Burster
	 * or the leap of a Latcher, and one stab.
	 */
	float GetMostSecondsToStrike(const AActor& Creature);

	/** @return How the creature stands to the nearest of the targets, by the numbers in PDUnitNumbers.h. */
	FStand FindStand(const AActor& Creature, const TArray<AActor*>& Targets, ECollisionChannel Channel);
}
