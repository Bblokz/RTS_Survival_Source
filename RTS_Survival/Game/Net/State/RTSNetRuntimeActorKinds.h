// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/State/RTSNetComponentLooks.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"

class AActor;
class UClass;

/** What the host's reading of one actor needs beside the actor. */
struct FRTSNetRuntimeActorReadContext
{
	FRTSNetComponentLookPaths Paths;
	// Out: every path number the state names.
	TArray<uint32>* PathNumbers = nullptr;
	uint32 ParentId = 0;
	// The actor was noted as hidden from every player but its owner.
	bool bIsConcealedFromOthers = false;
	// Seconds since the ledger first read the actor.
	double AgeSeconds = 0.0;
};

/** What showing a state on a copy needs beside the copy. */
struct FRTSNetRuntimeActorApplyContext
{
	FRTSNetComponentLookPaths Paths;
	// The player this client plays, for what only an owner sees.
	int32 LocalPlayer = 0;
	TFunction<AActor*(uint32)> FindCopy;
	// The first state this copy is shown, right after it was spawned.
	bool bIsFirstState = false;
};

/**
 * @brief The per-kind half of the runtime actor records: which actors the host tells of, what it reads of
 * them, and how a client's copy is set up and shown. One place for every class the mechanism touches, so the
 * registry and the client table know no game class.
 */
struct FRTSNetRuntimeActorKinds
{
	/**
	 * @brief Host: the kind of an actor the world spawned, by its class family; None for an actor clients are
	 * not told of by its class alone (a preview, a remnant: those are noted by the game's code).
	 * Never an actor that came with the map, one the engine replicates, one both sides spawn from the map's
	 * data (seeded spawns) or one a told expansion spawned as its own attachment.
	 */
	static ERTSNetRuntimeActorKind ClassifySpawned(const AActor& Actor);
	static AActor* EventTarget(AActor* Actor);
	static const AActor& AddressOwner(const AActor& Actor);
	static bool CanSendPosition(const AActor& Actor);
	static void Proof(const AActor& Actor, const FRTSNetRuntimeActorState& State, const FRTSNetRuntimeActorState* Previous);
	/** @return Whether a client may spawn this class for a record of that kind. */
	static bool GetIsClassOfKind(const UClass& Class, ERTSNetRuntimeActorKind Kind);
	/**
	 * @brief Host: reads what clients are shown of the actor.
	 * @return Seconds after which the actor is read again without anyone noting a change, for an actor in a
	 * phase in which its look changes by itself (a construction, a fall); zero when only a note makes it change.
	 */
	static double ReadState(const AActor& Actor, ERTSNetRuntimeActorKind Kind, const FRTSNetRuntimeActorReadContext& Context,
	                        FRTSNetRuntimeActorState& OutState);

	/** @brief Client: what must be set on a copy before its class's BeginPlay runs (its owner). */
	static void PrepareCopy(AActor& Copy, ERTSNetRuntimeActorKind Kind, const FRTSNetRuntimeActorState& State);
	/** @brief Client: right after the copy began play: what a copy of this kind never does by itself. */
	static void SettleCopy(AActor& Copy, ERTSNetRuntimeActorKind Kind);
	/**
	 * @brief Client: shows everything of the state but the place (the table moves the copy).
	 * @return False while an asset the state names is still loading: call again later with the same state.
	 */
	static bool ApplyState(AActor& Copy, ERTSNetRuntimeActorKind Kind, const FRTSNetRuntimeActorState& State,
	                       const FRTSNetRuntimeActorState* PreviousState, const FRTSNetRuntimeActorApplyContext& Context);
	/** @brief Client: moves the copy; a kind whose physics must follow has its own way. */
	static void MoveCopy(AActor& Copy, ERTSNetRuntimeActorKind Kind, const FTransform& Transform);
	/** @brief Client: what the copy's class would do in the death code a removed copy never runs. */
	static void PrepareRemoval(AActor& Copy, ERTSNetRuntimeActorKind Kind);
	/** @brief Client: per frame, for a kind whose copy animates between two states (a trench being dug). */
	static bool AdvanceCopy(AActor& Copy, ERTSNetRuntimeActorKind Kind, float DeltaSeconds);
};
