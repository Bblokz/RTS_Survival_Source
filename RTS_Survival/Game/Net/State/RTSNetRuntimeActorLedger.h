// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"

/** Counters of the host's ledger of runtime actors. */
struct FRTSNetRuntimeActorLedgerStats
{
	int64 ActorsAdded = 0;
	int64 ActorsRemoved = 0;
	// States handed in that differed from the one held.
	int64 StateChanges = 0;
	int64 MapActorOwnerChanges = 0;
};

/** @brief Keep each outstanding id once, in first-change order for one reliable feed. */
struct FRTSNetRuntimePendingIds
{
	TArray<uint32> Ids;
	TSet<uint32> Pending;
	int32 First = 0;

	void Add(const uint32 Id)
	{
		bool bAlreadyQueued = false;
		Pending.Add(Id, &bAlreadyQueued);
		if (not bAlreadyQueued)
		{
			Ids.Add(Id);
		}
	}
	void DropConsumed();
};

/** @brief Retain only live entries for late joiners. Active feeds receive changes, including removals, independently. */
class FRTSNetRuntimeActorLedger
{
public:
	struct FEntry
	{
		// None for the owner of a map actor (LevelPackage, ActorName and State.OwningPlayer hold it).
		ERTSNetRuntimeActorKind Kind = ERTSNetRuntimeActorKind::None;
		uint32 ClassNumber = 0;
		// Counts up with every change of the entry; a feed remembers the one it told.
		uint32 Version = 1;
		FRTSNetRuntimeActorState State;
		// Numbers of the path table the state names in its extra (meshes, materials, component names).
		TArray<uint32> PathNumbers;
		FString LevelPackage;
		FString ActorName;
	};

	/**
	 * @return The number of the class, from 1; the same for the same path. The table is also used for every
	 * other text a state names by number: the path of a mesh or a material, the name of a component.
	 */
	uint32 GetOrAddClass(const FString& ClassPath);
	/** @return Null for a number that was never given out. */
	const FString* FindClassPath(uint32 ClassNumber) const;
	int32 GetNumClasses() const { return M_ClassPaths.Num(); }

	/**
	 * @param PathNumbers The numbers the state's extra names; a client is told their texts before the state.
	 * @return The new actor's id.
	 */
	uint32 AddActor(ERTSNetRuntimeActorKind Kind, uint32 ClassNumber, const FRTSNetRuntimeActorState& State,
	                const TArray<uint32>* PathNumbers = nullptr);
	/** @return Whether the state differed from the one held (and the change was logged). False for an unknown id. */
	bool SetState(uint32 ActorId, const FRTSNetRuntimeActorState& State, const TArray<uint32>* PathNumbers = nullptr);
	/** @return False for an id that is not held (any more). */
	bool RemoveActor(uint32 ActorId);
	/** @brief Notes the owner a map actor has now; the same owner as held is no change. */
	void SetMapActorOwner(const FString& LevelPackage, const FString& ActorName, uint8 OwningPlayer);

	/** @return Null for an id that is not held (any more): the actor is gone. */
	const FEntry* Find(uint32 Id) const { return M_Entries.Find(Id); }
	int32 GetNumEntries() const { return M_Entries.Num(); }
	int32 GetNumChanges() const { return M_Entries.Num(); }
	TSharedPtr<FRTSNetRuntimePendingIds> Subscribe() const;
	uint32 GetLastIdGivenOut() const { return M_LastId; }
	const FRTSNetRuntimeActorLedgerStats& GetStats() const { return M_Stats; }

private:
	TMap<uint32, FEntry> M_Entries;
	void Notify(uint32 Id);
	mutable TArray<TWeakPtr<FRTSNetRuntimePendingIds>> M_Subscribers;
	TArray<FString> M_ClassPaths;
	TMap<FString, uint32> M_ClassNumbers;
	// Level, a separator and name of a map actor whose owner is held, to its entry's id.
	TMap<FString, uint32> M_MapOwnerIds;
	FRTSNetRuntimeActorLedgerStats M_Stats;
	uint32 M_LastId = 0;
};

/** Counters of one client's feed. */
struct FRTSNetRuntimeActorFeedStats
{
	int64 PathsRefused = 0;
	int64 ClassRecords = 0;
	int64 SpawnedRecords = 0;
	int64 StateRecords = 0;
	int64 RemovedRecords = 0;
	int64 MapActorOwnerRecords = 0;
	// Actors that were gone before this client was ever told of them: nothing was sent.
	int64 NeverTold = 0;
	int64 BodyBytes = 0;
};

/**
 * @brief Host side, one per client: what of the ledger this client was told. Collect walks outstanding ids
 * in first-change order and hands out the records the client is owed, in an order the client can
 * carry out as it reads: a class before the first spawn that names it, a spawn before any state of its actor.
 * The caller must send every body it is handed, reliably and in order. Pure.
 */
class FRTSNetRuntimeActorFeed
{
public:
	/**
	 * @param MaxChanges How many pending ids to walk at most in this call; the rest waits for the next.
	 * @return How many bodies were handed out.
	 */
	int32 Collect(const FRTSNetRuntimeActorLedger& Ledger, TFunctionRef<void(const TArray<uint8>& Body)> Emit,
	              int32 MaxChanges = MAX_int32);
	bool GetIsBehind(const FRTSNetRuntimeActorLedger& Ledger) const { return M_Queue ? not M_Queue->Pending.IsEmpty() : Ledger.GetNumEntries() > 0; }
	bool WasTold(const uint32 Id) const { return M_ToldVersions.Contains(Id); }
	int32 GetNumActorsTold() const { return M_ToldVersions.Num(); }
	const FRTSNetRuntimeActorFeedStats& GetStats() const { return M_Stats; }

private:
	void Hand(const TArray<uint8>& Body, TFunctionRef<void(const TArray<uint8>& Body)> Emit, int32& InOutNumBodies);
	// Tells the text of a number of the path table, once per client.
	bool TellPath(const FRTSNetRuntimeActorLedger& Ledger, uint32 PathNumber,
	              TFunctionRef<void(const TArray<uint8>& Body)> Emit, int32& InOutNumBodies);

	// Id to the version of its entry the client was told; an id that is not here was never told or is gone.
	TMap<uint32, uint32> M_ToldVersions;
	TSet<uint32> M_ToldClasses;
	TArray<uint8> M_Body;
	FRTSNetRuntimeActorFeedStats M_Stats;
	TSharedPtr<FRTSNetRuntimePendingIds> M_Queue;
	TMap<uint32, FRTSNetRuntimeActorState> M_LineBaselines;
	void CollectId(const FRTSNetRuntimeActorLedger& Ledger, uint32 Id,
	               TFunctionRef<void(const TArray<uint8>& Body)> Emit, int32& NumBodies);
	void MakeUpdate(uint32 Id, const FRTSNetRuntimeActorLedger::FEntry& Entry);
};
