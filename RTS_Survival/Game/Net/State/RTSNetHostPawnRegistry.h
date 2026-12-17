// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/**
 * @brief Host side of a networked match: prepares every vehicle and aircraft pawn for the state channel, from
 * outside the unit classes. Such a pawn keeps replicating as an actor, so a client gets it and loses it with the
 * engine's own spawn and removal, but it becomes always relevant, stops sending engine movement and drops to a
 * low update rate; where it is travels in the state batches instead. Soldiers are not touched: they reach a
 * client as puppets of their squad, not as replicated actors.
 * Used by the host's ARTSNetStateChannel only: register every pawn of the world once, then each pawn in the
 * frame it spawns, which is before its first replication. Never touched in a standalone game.
 */
struct FRTSNetHostPawnRegistry
{
	// Updates per second the engine still sends for a unit pawn: what is left are rare step values.
	static constexpr float UnitNetUpdateFrequency = 2.f;

	/** @return Whether the actor is a vehicle or an aircraft: the unit pawns a client gets as replicated actors. */
	static bool GetIsUnitPawn(const AActor& Actor);

	/**
	 * @brief Sets the replication of one actor up when it is a replicating unit pawn that was not set up before.
	 * @return Whether this call changed the actor.
	 */
	bool TryRegister(AActor* Actor);

	/** @return How many pawns of the world this call set up. */
	int32 RegisterAllOf(UWorld& World);

	int32 GetNumRegistered() const { return M_NumRegistered; }

private:
	int32 M_NumRegistered = 0;
};
