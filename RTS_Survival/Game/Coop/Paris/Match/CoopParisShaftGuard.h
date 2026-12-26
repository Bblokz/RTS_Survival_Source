// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class ASquadUnit;
struct FCoopParisMap;

/**
 * @brief Keeps soldiers out of the three shafts, on the host; the guest sees the result through the normal movement.
 * The shafts are no navigation mesh, but a soldier whose straight step leads over the rim fell 6 m and stayed there. A wall
 * would do it too, but the growth traces the world to find its ground and would stop at that wall.
 */
class FCoopParisShaftGuard
{
public:
	void Step(UWorld& World, const FCoopParisMap& Map);
	/** @return Whether a soldier at this place is below the street in one of the shafts. */
	static bool GetIsInShaft(const FCoopParisMap& Map, const FVector& Place);

private:
	/** @return Index of the shaft with this place in its circle, or INDEX_NONE. */
	static int32 FindShaft(const FCoopParisMap& Map, const FVector& Place, double RadiusCm);
	/** Forbids stepping over an edge while the soldier is near a shaft. */
	void GuardEdge(ASquadUnit& Soldier, bool bIsNear);
	/** Back to the nearest walkable street; the running order continues from there. */
	static void Lift(UWorld& World, ASquadUnit& Soldier, const FVector& Shaft);

	TSet<TWeakObjectPtr<ASquadUnit>> M_Guarded;
};
