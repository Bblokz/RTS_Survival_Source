// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UWorld;

/** What Les Invalides does for the units around it. */
struct FCoopParisRepair
{
	FVector Centre = FVector::ZeroVector;
	float RadiusCm = 0.f;
	// Share of full health per pass.
	float Share = 0.f;
	float SecondsOutOfCombat = 0.f;

	/** @return Health for one unit in one pass; zero for a unit that is too far away or still fights. */
	float GetHealing(double DistanceCm, float SecondsSinceCombat, float MaxHealth) const;

	/** Host: one pass over the soldiers and vehicles of both players; the net layer brings the health to the guest. */
	void Run(const UWorld& World) const;
};
