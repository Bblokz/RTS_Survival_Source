// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

enum class EWorldBuilderExplosionSize : uint8;
enum class EWorldBuilderFireSize : uint8;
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
	void ShowExplosion(const UWorld& World, const FVector& Place, EWorldBuilderExplosionSize Size);
	/** @param Seconds How long the visual fire lasts. */
	void ShowFire(const UWorld& World, const FVector& Place, EWorldBuilderFireSize Size, float Seconds);
}
