// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

class ICommands;

/** What a unit is told to do, as far as it decides who chooses its target. */
enum class EPurpleDeathOrders : uint8
{
	// It stands and shoots what it finds.
	None,
	// It drives or does something else, and shoots what it finds on the way.
	Busy,
	// It attacks what its player named.
	Attacks
};

/**
 * @brief Host only. An attack move keeps a target until it is dead, so units that began on the nest would stay on it when
 * new roots shield it, or on a free spine that hides again. This ends that one fight; the attack move goes on and takes
 * what is offered. An attack that a player ordered itself goes on, unless an attack move is queued behind it: that reads the same.
 */
class FPurpleDeathAttackMoves
{
public:
	/**
	 * @brief Only for a unit that has something offered in range, else it would drive on into the cover.
	 * @param Unit Vehicle or squad.
	 * @param Hidden The target that is no longer offered.
	 * @param Time Seconds of the growth.
	 * @return Whether its fight was ended.
	 */
	bool HandBack(AActor& Unit, const AActor& Hidden, float Time);

	/**
	 * @brief The rule itself, without a world.
	 * @param Orders Who holds the queue of the unit.
	 * @param bAimsAtHidden False for a unit that already shoots something else: it keeps that until it is dead or out of reach.
	 * @param Time Seconds of the growth.
	 * @return Whether the fight was ended.
	 */
	bool HandBack(ICommands& Orders, bool bAimsAtHidden, float Time);

	static EPurpleDeathOrders GetOrders(ICommands& Orders);

	/** @return Whether the main gun of a vehicle or any soldier of a squad has a target, also one behind a wall. */
	static bool GetHasTarget(const AActor& Unit);

	/**
	 * @brief A gun without a target for a moment only changes from one to the next.
	 * @param Unit Vehicle or squad.
	 * @param bHasTarget What GetHasTarget says now.
	 * @param Time Seconds of the growth.
	 * @return False once it has had no target for a second in which it was near.
	 */
	bool GetIsBusy(FObjectKey Unit, bool bHasTarget, float Time);

private:
	// When a unit may be handed back again: whatever keeps it there, it must not lose its fire over it.
	TMap<FObjectKey, float> M_NextTimes;

	struct FIdle
	{
		float Since = 0.f;
		float LastLook = 0.f;
	};
	TMap<FObjectKey, FIdle> M_Idles;
};
