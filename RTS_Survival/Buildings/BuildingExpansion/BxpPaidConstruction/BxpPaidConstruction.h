// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "BxpPaidConstruction.generated.h"

enum class EPlayerError : uint8;
class UPlayerResourceManager;

/**
 * @brief A new building expansion that pays for itself while it is built, like a field defense queue item: the cost
 * is spread over one payment per construction second and the construction only advances by what was paid.
 * When the player is short the construction stalls until the resource comes in; nothing is asked at placement.
 * @note Expansions of one owner build one at a time, in the order they were placed (see GetQueueOrder).
 */
USTRUCT()
struct FBxpPaidConstruction
{
	GENERATED_BODY()

	/**
	 * @brief Starts paying for a construction.
	 * @param TotalCost The expansion's full price when it was placed.
	 * @param BuildingTime The construction time in seconds; one payment per started second.
	 * @param ResourceManager The paying player's resources.
	 */
	void Start(const TMap<ERTSResourceType, int32>& TotalCost, const float BuildingTime,
	           UPlayerResourceManager* ResourceManager);

	/** @return True once Start ran, until Reset; also after the last payment. */
	bool GetIsStarted() const { return bM_IsStarted; }

	/** @return True while this construction still has payments to make. */
	bool GetIsActive() const { return bM_IsStarted && M_PaidTicks < M_TotalTicks; }

	/**
	 * @brief Pays the next construction second if the player can afford it.
	 * @param OutShortfall The resource shortfall when the player cannot pay; Error_None otherwise.
	 * @return Whether the second was paid.
	 */
	bool TryPayNextTick(EPlayerError& OutShortfall);

	/** @return How much of the construction is paid for, 0..1. */
	float GetPaidFraction() const;

	/** @return What the player has paid so far; a cancelled construction refunds this. */
	const TMap<ERTSResourceType, int32>& GetPaidCost() const { return M_PaidCost; }

	/** @return What is still to be paid until the construction is finished. */
	TMap<ERTSResourceType, int32> GetRemainingCost() const;

	/** @return Placement order; the lowest unfinished one of an owner is the one that builds. */
	int64 GetQueueOrder() const { return M_QueueOrder; }

	UPlayerResourceManager* GetResourceManager() const { return M_ResourceManager.Get(); }

	/** @brief Forgets the construction, e.g. after its payments were refunded. */
	void Reset();

private:
	UPROPERTY()
	TMap<ERTSResourceType, int32> M_TotalCost;

	UPROPERTY()
	TMap<ERTSResourceType, int32> M_PaidCost;

	UPROPERTY()
	TWeakObjectPtr<UPlayerResourceManager> M_ResourceManager;

	int32 M_TotalTicks = 0;
	int32 M_PaidTicks = 0;
	int64 M_QueueOrder = 0;
	bool bM_IsStarted = false;

	/** @return The cost of the next tick; all ticks together add up to the total cost exactly. */
	TMap<ERTSResourceType, int32> GetNextTickCost() const;
};
