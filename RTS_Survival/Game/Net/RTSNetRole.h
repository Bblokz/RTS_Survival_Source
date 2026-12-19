// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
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
	static FName LingeringTag()
	{
		static const FName Tag(TEXT("RTSNetRetiredBody"));
		return Tag;
	}
	static FORCEINLINE bool GetIsLingeringDeadPawn(const AActor* Actor)
	{
		return FRTSPlayerStates::NetworkWorlds && Actor && Actor->ActorHasTag(LingeringTag());
	}
	/**
	 * @return True only in the world of a client that is connected to a host: the world has a net driver and its
	 * net mode is NM_Client. False in a standalone game (one pointer test), on a listen-server host, on a
	 * dedicated server and in a world that is only about to join.
	 */
	static FORCEINLINE bool GetIsConnectedClient(const UWorld* World)
	{
		return World != nullptr && World->GetNetDriver() != nullptr && World->GetNetMode() == NM_Client;
	}

	/** @brief Count the rejected entry before any timers, target scans or downstream fire calls. */
	static FORCEINLINE bool BlockClientFire(const UWorld* World, const char* Caller = __builtin_FUNCTION(),
	                                        const char* File = __builtin_FILE(), int32 Line = __builtin_LINE())
	{
		const bool bBlocked = GetIsConnectedClient(World);
		if (bBlocked)
		{
			NoteBlockedFire(World, Caller, File, Line);
		}
#if RTS_WITH_MAP_TESTS
		else if (GetIsNetworkedMatch(World))
		{
			// Audit every native gate's permitted path independently of its role predicate.
			AuditFireBody(World, Caller);
		}
#endif
		return bBlocked;
	}

	static FORCEINLINE bool BlockClientFire(const AActor* Owner, const char* Caller = __builtin_FUNCTION(),
	                                        const char* File = __builtin_FILE(), int32 Line = __builtin_LINE())
	{
		return FRTSPlayerStates::NetworkWorlds && Owner && BlockClientFire(Owner->GetWorld(), Caller, File, Line);
	}

	static FORCEINLINE bool GetIsConnectedClient(const AActor& Actor)
	{
		return FRTSPlayerStates::NetworkWorlds && GetIsConnectedClient(Actor.GetWorld());
	}

	static FORCEINLINE bool GetIsConnectedClient(const UActorComponent& Component)
	{
		return FRTSPlayerStates::NetworkWorlds && GetIsConnectedClient(Component.GetWorld());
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
	// Only these entry points have a corresponding Blueprint native thunk.
	static FORCEINLINE bool BlockAutoEngage(const AActor& Owner, const char* Caller = __builtin_FUNCTION(),
	                                        const char* File = __builtin_FILE(), int32 Line = __builtin_LINE())
	{
		if (not GetIsConnectedClient(Owner))
		{
			return false;
		}
#if RTS_WITH_MAP_TESTS
		if (NoteBlueprintAttempt(Owner, Caller))
		{
			return true;
		}
#endif
		NoteBlockedFire(Owner.GetWorld(), Caller, File, Line);
		return true;
	}

#if RTS_WITH_MAP_TESTS
	static void AuditFireBody(const UWorld* World, const char* Caller = __builtin_FUNCTION());
#endif
private:
#if RTS_WITH_MAP_TESTS
	static bool NoteBlueprintAttempt(const AActor& Owner, const char* Caller);
#endif
	static void NoteBlockedFire(const UWorld* World, const char* Caller, const char* File, int32 Line);
};
