// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "SkirmishPersonality.generated.h"

// Saved maps of the world builder hold these numbers: only add at the end.
UENUM(BlueprintType)
enum class ESkirmishPersonality : uint8
{
	Balanced,
	Aggressive,
	Defensive,
	Steamroller
};

// Saved maps of the world builder hold these numbers: only add at the end.
UENUM(BlueprintType)
enum class ESkirmishBuildFocus : uint8
{
	Normal,
	InfantryAndArmoredCars,
	TankLover,
	HeavyTankRoller,
	Turtle
};
