// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"

class UPlayerPortraitManager;
class UW_MissionCameraTour;
class UW_Portrait;

/** The HUD portrait's class and screen rect, read before a takeover hides the HUD. */
struct FHudPortraitPlace
{
	TSubclassOf<UW_Portrait> PortraitClass = nullptr;
	FVector2D ViewportPosition = FVector2D::ZeroVector;
	FVector2D ViewportSize = FVector2D::ZeroVector;
	// False when the HUD portrait was never laid out; the copy then fills the screen (its canvas places it).
	bool bHasRect = false;
};

/**
 * @brief Speaker and words of voice lines while a camera tour hides the HUD: read the place first, then host a copy on
 * the tour, then release it before the tour closes. Used by the single-player tour and the co-op films.
 */
struct FCameraTourPortrait
{
	static FHudPortraitPlace FindPlace(UObject* WorldContext, const UPlayerPortraitManager* PortraitManager);

	/** The portrait manager shows its portraits on the tour's copy from now on. */
	static void Host(UW_MissionCameraTour& Tour, UPlayerPortraitManager* PortraitManager,
	                 const FHudPortraitPlace& Place);

	/** Hands portraits back to the HUD portrait; a line still playing moves back with them. */
	static void Release(const UW_MissionCameraTour& Tour, UPlayerPortraitManager* PortraitManager);
};
