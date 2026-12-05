// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UW_HealthBar;
struct FHitResult;

/**
 * @brief Finds the unit whose health bar is under the mouse, so a click on a bar selects or targets its unit.
 * Health bars are screen-space widget components: Slate draws them in the viewport's widget layer and they have no
 * collision, so the cursor trace passes through them to whatever is behind. This asks the game window's Slate hit
 * test grid instead, the same data Slate routes the click with: a hidden bar is never found, and a menu or HUD panel
 * drawn over a bar wins over it.
 */
struct RTS_SURVIVAL_API FHealthBarCursorPick
{
	/** @return The unit of the health bar under the mouse cursor, or null. */
	static AActor* GetUnitOfHealthBarUnderCursor();

	/**
	 * @param AbsolutePosition Desktop-space Slate position (the space FSlateApplication::GetCursorPos uses).
	 * @return The unit of the health bar at that position, or null. A squad's bar gives one of its living soldiers,
	 * since clicks select and target squads through their soldiers.
	 */
	static AActor* GetUnitOfHealthBarAtPosition(const FVector2D& AbsolutePosition);

	/**
	 * Points the cursor hit at the unit of the health bar under the cursor. The hit location stays the ground under
	 * the cursor, which move previews, placement and ground abilities use; without a ground hit it becomes the unit's
	 * location.
	 * @return Whether a bar was under the cursor.
	 */
	static bool ApplyHealthBarUnderCursor(FHitResult& InOutHit);

private:
	static AActor* GetUnitOfHealthBar(const UW_HealthBar& HealthBar);
};
