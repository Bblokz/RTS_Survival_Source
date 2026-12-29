// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/** Questions that shared code asks about the units of the Purple Death. */
namespace PDUnits
{
	/** @return Whether the actor is a creature of the Purple Death: the growth does not eat, strike or swallow it. */
	bool GetIsOfGrowth(const AActor* Actor);

	/** @return Which way a hit pushes the unit, flat; zero when nobody knows where the hit came from. */
	FVector GetPushOfHit(const AActor& Unit, const AActor* DamageCauser);

	/** @return Whether the ground at this place is under the growth's cover. False on maps without growth. */
	bool GetStandsOnGrowth(const AActor& Actor);
}
