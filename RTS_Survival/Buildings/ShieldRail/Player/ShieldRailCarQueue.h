// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UTrainerComponent;
struct FTrainingOption;
enum class EShieldRailDepotItem : uint8;

/** What became of a car whose build time is over. */
enum class EShieldRailCarDelivery : uint8
{
	Delivered,
	// Another car is still in the hall, or its exit is cut: ask again a little later.
	Waiting,
	// There is no longer room for it.
	Refused
};

/**
 * The gun cars and carts of a Shield rail base in the queue of its HQ. They cost and take time like any unit there, but
 * come out of the hall onto the track instead of being spawned at the trainer.
 */
namespace ShieldRailCarQueue
{
	bool GetIsCar(const FTrainingOption& Option);
	/** @return How many queued cars share the limit of this kind of car: gun cars of all designs count together. */
	int32 CountQueued(const TMap<FTrainingOption, int32>& QueueCounts, EShieldRailDepotItem Item);
	/** @return Why one more of these cannot be queued, counting those that already are; empty when it can. */
	FText GetQueueRefusal(const UTrainerComponent& Trainer, const FTrainingOption& Option);
	/**
	 * @brief Lets a car that was paid for come out of the hall.
	 * @param Trainer The HQ that built it.
	 * @param Option The car.
	 * @param OutRefusal Why there is no room for it; only set when it is refused.
	 */
	EShieldRailCarDelivery Deliver(const UTrainerComponent& Trainer, const FTrainingOption& Option, FText& OutRefusal);
}
