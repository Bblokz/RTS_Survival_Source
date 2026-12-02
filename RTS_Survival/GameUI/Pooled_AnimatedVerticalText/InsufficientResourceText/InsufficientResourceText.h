// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

enum class EPlayerError : uint8;

/**
 * @brief Construction sites that stall because the player cannot pay (field defenses, trenches, wire lines) keep one
 * of these and call TryShow each time paying fails; it shows the red "Not Enough <Resource>!" text at the site.
 * The text repeats while the site keeps waiting, but never faster than the previous text takes to fade out.
 */
struct FInsufficientResourceText
{
	/**
	 * @brief Shows the text for the shortfall at the location unless one was shown here too recently.
	 * @param WorldContextObject Any object in the world of the construction site.
	 * @param PlayerError Why paying failed; nothing is shown for an error that is not a resource shortfall.
	 * @param WorldLocation The ground location of the construction site.
	 * @return Whether a text was shown.
	 */
	bool TryShow(const UObject* WorldContextObject, const EPlayerError PlayerError, const FVector& WorldLocation);

	/** @return The rich text for a resource shortfall; empty for an error that is not one. */
	static FString GetNotEnoughResourceRichText(const EPlayerError PlayerError);

private:
	// Negative until the first text was shown so that the first stall shows the text at once.
	float M_LastShownTime = -1.f;
};
