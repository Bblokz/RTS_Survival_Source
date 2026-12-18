// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

/**
 * @brief What the code of the game tells the host's ledger of runtime actors (FRTSNetHostRuntimeActors), for
 * the things the ledger cannot see by itself: that an actor's look changed, that an actor of no known class is
 * something clients must be shown, that a map actor changed hands. Each call is one line at the place where
 * the game makes the change, and in a standalone game it returns at the test of the world's net driver (the
 * actor's world and one pointer). On a connected client the calls do nothing either: a client tells nobody.
 * @note Nothing here changes what the game does; the ledger reads the actor later, in the host's state pass.
 */
struct FRTSNetRuntimeActorNotes
{
	/** @brief The look of an actor the clients are shown changed (status, level, mesh): it is read again. */
	static FORCEINLINE void NoteLookChanged(const AActor* Actor)
	{
		if (Actor != nullptr && FRTSNetRole::GetIsNetworkedMatch(Actor->GetWorld()))
		{
			NoteLookChangedInMatch(*Actor);
		}
	}

	/** @brief A death left this actor behind (a wreck, a ruin): clients are shown it, whatever its class. */
	static FORCEINLINE void NoteRemnantSpawned(AActor* Remnant)
	{
		if (Remnant != nullptr && FRTSNetRole::GetIsNetworkedMatch(Remnant->GetWorld()))
		{
			NoteRemnantSpawnedInMatch(*Remnant);
		}
	}

	/**
	 * @brief A trench or a barrier line stopped being a placement preview and is being built: from here on
	 * clients are shown it. Before this call it is the issuing player's own preview and nobody else's.
	 */
	static FORCEINLINE void NoteLineConstructionStarted(AActor* Line)
	{
		if (Line != nullptr && FRTSNetRole::GetIsNetworkedMatch(Line->GetWorld()))
		{
			NoteLineConstructionStartedInMatch(*Line);
		}
	}

	/** @brief An actor placed in the map has another owner now (a supply point that was taken). */
	static FORCEINLINE void NoteMapActorOwner(const AActor* MapActor, const uint8 OwningPlayer)
	{
		if (MapActor != nullptr && FRTSNetRole::GetIsNetworkedMatch(MapActor->GetWorld()))
		{
			NoteMapActorOwnerInMatch(*MapActor, OwningPlayer);
		}
	}

private:
	// Game/Net/State/RTSNetHostRuntimeActors.cpp. Each leaves at once on a connected client.
	static void NoteLookChangedInMatch(const AActor& Actor);
	static void NoteRemnantSpawnedInMatch(AActor& Remnant);
	static void NoteLineConstructionStartedInMatch(AActor& Line);
	static void NoteMapActorOwnerInMatch(const AActor& MapActor, uint8 OwningPlayer);
};
