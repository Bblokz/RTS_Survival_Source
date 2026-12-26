// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AWarsawDirector;
enum class EWarsawPocket : uint8;

/** @brief Reads and uses the mission's plate in the tactical map like a player, for tests without a person. */
namespace WarsawPlateProbe
{
	/** @return Is the plate in the open map, what stands on it, and which widgets of the mission are in the battlefield view. */
	FString Describe(const AWarsawDirector& Director);
	/** @brief Opens the tactical map, or closes it. */
	FString ToggleMap(const AWarsawDirector& Director);
	/** @brief Fires the event of the button of the newest truck on the plate; works with a closed map too. */
	FString Press(const AWarsawDirector& Director, EWarsawPocket Pocket);
	/**
	 * @brief Moves the mouse onto that button and clicks, through everything that lies above it on the screen.
	 * @note A game without a graphics card only knows where a button lies with -dpcvars=Slate.SkipWidgetDrawingInHeadlessMode=0.
	 */
	FString Click(const AWarsawDirector& Director, EWarsawPocket Pocket);
}
