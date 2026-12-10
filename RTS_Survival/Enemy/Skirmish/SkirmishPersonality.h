// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "SkirmishPersonality.generated.h"

UENUM(BlueprintType)
enum class ESkirmishPersonality : uint8
{
	Balanced,
	Aggressive,
	Defensive,
	Steamroller
};

UENUM(BlueprintType)
enum class ESkirmishBuildFocus : uint8
{
	Normal,
	InfantryAndArmoredCars,
	TankLover,
	HeavyTankRoller,
	Turtle
};
