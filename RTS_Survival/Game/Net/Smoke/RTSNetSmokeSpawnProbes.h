// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSNetSmokeGateProbes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "UObject/ObjectKey.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class UWorld;

/**
 * @brief The spawning and overlap gate checks of the two-process net smoke test (-NetSmokeHost / -NetSmokeClient).
 * A client may hold three kinds of actors: copies it loaded with the map, actors the host sent, and actors of a
 * short list of classes that are only looks or pools (sound, widgets, parked ragdolls, dormant projectiles, its own
 * camera and HUD). Every other actor the client spawned itself is a gameplay actor the host knows nothing of.
 */
namespace RTSNetSmoke
{
	/** What the listeners of the spawn watch count; shared with them so a late call finds valid memory. */
	struct FClientSpawnWatchCounts
	{
		bool bIsWatching = false;
		// Gameplay actors this client removed by itself while they still counted as alive, per class.
		TMap<FString, int32> RemovedAlivePerClass;
		int32 RemovedAfterDeath = 0;
		// Actors of the map this client destroyed because the host said they are gone (a world message), with
		// what they took along: the host's removal, not counted above.
		int32 RemovedOnHostWorldRecord = 0;
		// Gameplay actors that were in the world when the watch began and are not driven by the host.
		TSet<FObjectKey> WatchedGameplayActors;
	};

	/** What the client remembers between the start of the spawn watch and its end. */
	struct FClientSpawnWatch
	{
		bool bHasBegun = false;
		TWeakObjectPtr<UWorld> World;
		FDelegateHandle ActorDestroyedHandle;
		TSharedPtr<FClientSpawnWatchCounts> Counts;
	};

	/** @brief Starts counting the gameplay actors this client removes by itself. */
	void BeginClientSpawnWatch(UWorld& World, FClientSpawnWatch& Watch);

	/** @brief Stops counting; safe to call when the watch never began. */
	void ReleaseClientSpawnWatch(FClientSpawnWatch& Watch);

	/**
	 * @brief Reports the three checks of client gate 5 from what the client did by itself: which actors it holds
	 * that it spawned itself, whether a squad holds soldiers of its own, and what it removed during the watch.
	 * Call before the client tries anything itself.
	 * @param OutResults One entry per check, in a fixed order.
	 */
	void JudgeClientSpawning(UWorld& World, FClientSpawnWatch& Watch, TArray<FGateCheckResult>& OutResults);

	/**
	 * @brief The client tries what the gates must stop: it asks for the removal of one building expansion, lets a
	 * vehicle that is heavy enough overlap crushable props and lets a unit of the human player overlap pickups,
	 * through their own overlap events. A pair that could not change anything without the gate is not counted.
	 * @param InOutSpawnResults The results of JudgeClientSpawning; the removal check fails when the removal worked.
	 * @param OutOverlapResult The check of client gate 6.
	 */
	void ProbeClientRemovalAndOverlaps(UWorld& World, TArray<FGateCheckResult>& InOutSpawnResults,
	                                   FGateCheckResult& OutOverlapResult);

	/** @brief The names of the checks above, in the order they are reported, for a watch that never began. */
	TArray<FString> GetSpawnAndOverlapCheckNames();
}

#endif // RTS_WITH_MAP_TESTS
