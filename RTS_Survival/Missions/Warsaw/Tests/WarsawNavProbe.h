// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UWorld;

/** @brief Test words that measure how standing vehicles mark the navigation mesh again and again. They repair nothing. */
namespace WarsawNavProbe
{
	/**
	 * @brief Watches every vehicle for a while, then logs for each how often its root was set, how often it really moved and how far.
	 * @param Seconds Real seconds; the log lines come when they are over.
	 */
	FString Tremble(UWorld& World, const double Seconds);

	/** @brief Turns the marking of all vehicles that stand still now off or on, to measure what it costs. */
	FString SetMarks(UWorld& World, const bool bIsOn);
}
