// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * @brief A number host and client both have for the same actor, for a choice both must make alike without a
 * word between them (which of several turret classes a mount gets). In a standalone game there is no such
 * number and the caller keeps its own random choice.
 */
struct FRTSNetSharedPick
{
	/**
	 * @brief Keep independent mounts deterministic in a networked world.
	 * @param Actor Mount owner.
	 * @param MountName Component name shared by the two instances.
	 * @return False in a standalone game (one test of the world's net driver) and for an actor the two sides
	 * share no name for: one that is neither part of the map nor replicated by the engine.
	 * @param OutNumber The same on host and client for this actor; spread like a hash.
	 */
	static bool TryGetSharedNumber(const AActor& Actor, const FString& MountName, uint32& OutNumber);
};
