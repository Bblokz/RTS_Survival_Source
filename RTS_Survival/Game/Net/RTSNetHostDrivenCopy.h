// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

/**
 * @brief The mark of a host-driven copy: an actor a connected client spawned itself because the host told it to
 * (FRTSNetClientRuntimeActors), which shows what the host's actor shows and decides nothing. Such a copy has
 * ROLE_Authority on the client, so no test of the role tells it from an actor the client may run itself; the
 * mark does. It is set between SpawnActorDeferred and FinishSpawning, so PostInitializeComponents and BeginPlay
 * of the copy's class can ask for it. Native components register before the mark is set (the engine registers
 * them inside the deferred spawn): a component's OnRegister must not ask.
 * @note Most gates need no mark: on a connected client every actor of the game's rules is a copy, of the map or
 * of the host, and FRTSNetRole::GetIsConnectedClient is the test. The mark is for the few places where a copy
 * the host drives must differ from one the client loaded with the map.
 */
struct FRTSNetHostDrivenCopy
{
	/** @return The actor tag that marks a copy. Never on an actor of a standalone game or of a host. */
	static FName GetTag()
	{
		static const FName Tag(TEXT("RTSNetHostDrivenCopy"));
		return Tag;
	}

	/** @brief Marks a copy; call before FinishSpawning. */
	static void Mark(AActor& Copy)
	{
		Copy.Tags.AddUnique(GetTag());
	}

	/**
	 * @return True only for a marked actor in the world of a connected client. A standalone game and a host
	 * leave at the one pointer test of FRTSNetRole, before the tags are looked at.
	 */
	static FORCEINLINE bool GetIsCopy(const AActor& Actor)
	{
		return FRTSNetRole::GetIsConnectedClient(Actor) && Actor.Tags.Contains(GetTag());
	}
};
