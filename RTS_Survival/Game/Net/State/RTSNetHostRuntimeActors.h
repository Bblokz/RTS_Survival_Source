// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/State/RTSNetPoolSlots.h"
#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorLedger.h"

class AActor;
class UClass;
class UWorld;

/** Counters of the host's watch over runtime actors. */
struct FRTSNetHostRuntimeActorStats
{
	// Spawns whose class is one clients are told of: the only ones that cost more than a table lookup.
	int64 SpawnsOfToldClasses = 0;
	int64 ActorsRead = 0;
	// Reads of actors that change by themselves (constructions, falls), without a note.
	int64 TimedReads = 0;
	int64 Notes = 0;
	// Told actors that were gone before they were ever read: clients never hear of them.
	int64 GoneBeforeRead = 0;
	// Map actors whose owner changed in a level a client cannot name: not told.
	int64 OwnersNotToldForLevel = 0;
};

/**
 * @brief Host side, one per match (owned by URTSNetMatchBootstrap): finds the actors the host makes during a
 * match that clients must be shown, reads their look into the ledger and keeps it current.
 * - A spawn costs one lookup of the class in a table; only an actor of a told class is looked at again.
 * - A told actor is read in the frame after its spawn, when the code that spawned it has set it up. One that
 *   is destroyed before that is never told.
 * - After that an actor is read again only when the game's code notes a change (FRTSNetRuntimeActorNotes) or
 *   while it is in a phase that changes by itself, at the pace its kind asks for.
 * Nothing here changes an actor: it reads.
 */
class FRTSNetHostRuntimeActors
{
public:
	/** @return The watch of the host that runs this world; null in a standalone game and on a client. */
	static FRTSNetHostRuntimeActors* Find(const UWorld* World);

	/** @brief A new match in this world: forgets the last one and takes in what the host made before now. */
	void StartMatch(UWorld& World);
	void OnActorSpawned(AActor& Actor);
	void OnActorDestroyed(const AActor& Actor);

	void NoteLookChanged(const AActor& Actor);
	/** @brief An actor of no told class that clients are shown anyway, as this kind. */
	void NoteActorOfKind(AActor& Actor, ERTSNetRuntimeActorKind Kind);
	void NoteMapActorOwner(const AActor& MapActor, uint8 OwningPlayer);

	/** @brief Reads what is due. Safe to call from every client's channel: only the first call of a frame works. */
	void Update(double NowSeconds);

	const FRTSNetRuntimeActorLedger& GetLedger() const { return M_Ledger; }
	const FRTSNetHostRuntimeActorStats& GetStats() const { return M_Stats; }
	int32 GetNumTracked() const { return M_Tracked.Num(); }
	/** @return The id clients know the actor by; zero for an actor they are not told of. */
	uint32 FindId(const AActor& Actor) const;
	/** @brief For logs: every tracked actor that still exists, with its id and kind. */
	void ForEachTracked(TFunctionRef<void(const AActor& Actor, uint32 Id, ERTSNetRuntimeActorKind Kind)> Visit) const;

	FRTSNetPoolSlots& GetPools()
	{
		return M_Pools;
	}

private:
	FRTSNetPoolSlots M_Pools;
	struct FTracked
	{
		TWeakObjectPtr<AActor> Actor;
		int32 SweepIndex = INDEX_NONE;
		uint32 Id = 0;
		ERTSNetRuntimeActorKind Kind = ERTSNetRuntimeActorKind::None;
		double FirstReadSeconds = 0.0;
		// Zero: read only when noted.
		double NextReadSeconds = 0.0;
	};

	struct FPending
	{
		TWeakObjectPtr<AActor> Actor;
		// None: by its class.
		ERTSNetRuntimeActorKind NotedKind = ERTSNetRuntimeActorKind::None;
	};

	ERTSNetRuntimeActorKind GetKindOfClass(const UClass& Class);
	void TakeIn(AActor& Actor, ERTSNetRuntimeActorKind NotedKind, double NowSeconds);
	void Read(FTracked& Tracked, double NowSeconds);
	void Publish(FTracked& Tracked, const AActor& Actor, const FRTSNetRuntimeActorState& State);

	FRTSNetRuntimeActorLedger M_Ledger;
	void Forget(const FObjectKey& Key);
	void SweepDeadActors();
	void DrainPending(double NowSeconds);
	TArray<FObjectKey> M_SweepKeys;
	int32 M_SweepIndex = 0;
	TMap<FObjectKey, FTracked> M_Tracked;
	TMap<FObjectKey, FPending> M_Pending;
	TSet<FObjectKey> M_Noted;
	// Tracked actors with a NextReadSeconds.
	TArray<FObjectKey> M_Timed;
	// What the class of a spawned actor says, looked up once per class.
	TMap<FObjectKey, ERTSNetRuntimeActorKind> M_KindsByClass;
	TArray<uint32> M_PathNumbers;
	FRTSNetHostRuntimeActorStats M_Stats;
	uint64 M_LastUpdateFrame = 0;
};
