// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

enum class EPlayerError : uint8;
enum class ERTSResourceType : uint8;
class UPlayerResourceManager;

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
	 * @param MissingAmount How much more the site needs to finish; 0 shows no amount.
	 * @return Whether a text was shown.
	 */
	bool TryShow(const UObject* WorldContextObject, const EPlayerError PlayerError, const FVector& WorldLocation,
	             const int32 MissingAmount = 0);

	/** @return The rich text for a resource shortfall, with the missing amount when above 0; empty for other errors. */
	static FString GetNotEnoughResourceRichText(const EPlayerError PlayerError, const int32 MissingAmount = 0);

	/** @return "<Message> (<amount> missing)", or the message alone when nothing is known to be missing. */
	static FString AppendMissingAmount(const FString& NotEnoughMessage, const int32 MissingAmount);

	/**
	 * @brief How much more of the short resource the player needs to finish the site, not just its next step.
	 * @param ResourceManager The paying player's resources.
	 * @param PlayerError The shortfall of the step that could not be paid.
	 * @param RemainingCost What the site still has to pay until it is finished.
	 * @return The missing amount of the error's resource; 0 when it is not a resource shortfall.
	 */
	static int32 GetMissingAmountToFinish(const UPlayerResourceManager& ResourceManager, const EPlayerError PlayerError,
	                                      const TMap<ERTSResourceType, int32>& RemainingCost);

private:
	// Negative until the first text was shown so that the first stall shows the text at once.
	float M_LastShownTime = -1.f;
};
