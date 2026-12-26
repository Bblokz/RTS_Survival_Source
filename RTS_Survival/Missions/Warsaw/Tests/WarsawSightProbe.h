// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AWarsawDirector;

/**
 * @brief Test runs only: watches for a while who is seen and what every gun aims at. Sight is a plain circle for both sides, so it
 * compares the circles with what the fog says (delay and edge), and draws a line from every gun to its target to find walls between.
 * It changes nothing. Run it with and without a graphics card and compare.
 */
namespace WarsawSightProbe
{
	/** @param Seconds Seconds of the game clock; the result stands in the log afterwards. */
	FString Watch(AWarsawDirector& Director, double Seconds);
}
