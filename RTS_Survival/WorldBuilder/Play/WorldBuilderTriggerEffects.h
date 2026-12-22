// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UWorldBuilderTerrain;
struct FWorldBuilderMission;
struct FWorldBuilderPoint;
struct FWorldBuilderTrigger;

/** What the triggers of a custom map do to a running match, apart from the enemy forces and the objectives. */
namespace WorldBuilderTriggerEffects
{
	/** Puts the resources of a trigger into the storage of a player; what does not fit is lost. */
	void GiveResources(const UObject& WorldContext, const FWorldBuilderTrigger& Trigger, uint8 Player);
	/** Lets a player see a whole region for a while. Call on the host; the second player gets it with the shared sight. */
	void RevealRegion(UWorld& World, const UWorldBuilderTerrain& Terrain, const FWorldBuilderPoint& Region, uint8 Player);
	/** Marks the region of the objective that a trigger starts, on the ground and the minimap of this PC. */
	void MarkObjective(UWorld& World, const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger);
	/** Shows the message of a trigger, when it has one, to the person at this PC. */
	void ShowMessage(const UWorld& World, const FWorldBuilderTrigger& Trigger);
}
