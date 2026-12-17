// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

/**
 * @brief Answers which part of a networked game this process plays, for the gates that keep a joined client from
 * running the rules of the game.
 * @note Do not gate on GetNetMode() == NM_Client or IsNetMode(NM_Client) alone. A world without a net driver
 * derives its net mode from the address it is about to travel to (UWorld::AttemptDeriveFromURL), so a standalone
 * world reports NM_Client from the moment a join is asked for until the host's map is loaded, and a world that
 * plays a replay reports the mode of the replay. Only a world that holds a net driver is connected to a host.
 * @note While a client's world is torn down its net driver is already gone: these functions answer false there.
 */
struct FRTSNetRole
{
	/**
	 * @return True only in the world of a client that is connected to a host: the world has a net driver and its
	 * net mode is NM_Client. False in a standalone game (one pointer test), on a listen-server host, on a
	 * dedicated server and in a world that is only about to join.
	 */
	static FORCEINLINE bool GetIsConnectedClient(const UWorld* World)
	{
		return World != nullptr && World->GetNetDriver() != nullptr && World->GetNetMode() == NM_Client;
	}

	static FORCEINLINE bool GetIsConnectedClient(const AActor& Actor)
	{
		return GetIsConnectedClient(Actor.GetWorld());
	}

	static FORCEINLINE bool GetIsConnectedClient(const UActorComponent& Component)
	{
		return GetIsConnectedClient(Component.GetWorld());
	}

	/**
	 * @return True in a world that is part of a networked match, on the host and on a connected client alike: the
	 * world has a net driver. False in a standalone game (one pointer test) and in a world that is only about to
	 * join. For choices both sides of a match must make the same way, such as seeded picks at map start.
	 */
	static FORCEINLINE bool GetIsNetworkedMatch(const UWorld* World)
	{
		return World != nullptr && World->GetNetDriver() != nullptr;
	}
};
