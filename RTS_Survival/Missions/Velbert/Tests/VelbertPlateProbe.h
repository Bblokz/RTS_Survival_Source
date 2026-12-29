// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AVelbertDirector;
enum class EVelbertPlateButton : uint8;

/** @brief Reads and uses the control panel in the tactical map like a player, for tests without a person. */
namespace VelbertPlateProbe
{
	/** @return Is the panel in the open map, what stands on it, and which widgets of the mission are in the battlefield view. */
	FString Describe(const AVelbertDirector& Director);
	/** @brief Opens the tactical map, or closes it. */
	FString ToggleMap(const AVelbertDirector& Director);
	/** @param Word blackout, lie, dummy, basket or bridge. @return False for any other word. */
	bool TryParse(const FString& Word, EVelbertPlateButton& OutButton);
	/** @brief Fires the event of this button; works with a closed map too. */
	FString Press(const AVelbertDirector& Director, EVelbertPlateButton Button);
	/**
	 * @brief Moves the mouse onto that button and clicks, through everything that lies above it on the screen.
	 * @note A game without a graphics card only knows where a button lies with -dpcvars=Slate.SkipWidgetDrawingInHeadlessMode=0.
	 */
	FString Click(const AVelbertDirector& Director, EVelbertPlateButton Button);
}
