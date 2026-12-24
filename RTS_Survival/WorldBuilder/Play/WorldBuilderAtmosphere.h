// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderMission;
struct FWorldBuilderShownAction;
struct FWorldBuilderStatement;

/** The actions of triggers about light, sounds and effects, for the person at this PC. WorldBuilderTriggerEffects uses them. */
namespace WorldBuilderAtmosphere
{
	/** @return Whether the action is about the map as a whole or a region, and is done now. */
	bool TryShow(UWorld& World, const FWorldBuilderMission& Mission, const FWorldBuilderStatement& Action,
	             const FWorldBuilderShownAction& Shown);
	/** @param Place On the ground. @return Whether the action is an effect at a place, and is done now. */
	bool TryShowAt(const UWorld& World, const FVector& Place, const FWorldBuilderStatement& Action);
}
