// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientRuntimeActors.h"

class ULevel;
class UWorld;
struct FStreamableHandle;

/** Counters of the client's side of the world records. */
struct FRTSNetClientWorldStats
{
	int64 MessagesApplied = 0;
	int64 MessagesRefused = 0;
	// Classes the host named and this client asked the loader for; each once.
	int64 ClassLoadsRequested = 0;
	// Named classes the loader gave no handle for (a path that is no asset).
	int64 ClassLoadsRefused = 0;
	// Classes named beyond MaxHeldClasses; not loaded ahead, the engine loads them when their actor arrives.
	int64 ClassesOverLimit = 0;
	// Classes named while loading ahead is switched off (-RTSNetNoAsyncClassLoad): nothing was done.
	int64 ClassLoadsSwitchedOff = 0;
	// Copies taken out: destroyed (as the engine reports it) or, with the retire switch, hidden.
	int64 MapActorsRemoved = 0;
	// Copies the engine refused to destroy; they stand as they were.
	int64 MapActorsNotDestroyed = 0;
	// Copies that were not there when their record came and were found when their level was added.
	int64 MapActorsFoundLater = 0;
	// Records whose level was not loaded when they came: kept for the moment a level is added.
	int64 MapActorsLevelNotLoaded = 0;
	// Of those, the ones that found the list of kept records full (FRTSNetWaitingMapActors): lost.
	int64 MapActorsWaitingDropped = 0;
	// Names the host sent that this client holds no copy of (any more) in a level that is loaded: dropped.
	// And names of an actor that is not of a kind whose removal is told: nothing was done.
	int64 MapActorsNotFound = 0;
	int64 MapActorsRefused = 0;
	// Runtime actor records whose bytes could not be read: dropped.
	int64 RuntimeActorRecordsUnreadable = 0;
	// Map actors that changed hands on the host's word (a supply point), and words that found no such actor.
	int64 MapActorOwnersApplied = 0;
	int64 MapActorOwnersNotFound = 0;
};

/**
 * @brief Client side of the world records (FRTSNetWorldRecordWire): loads the classes the host says are in use
 * in the background and keeps them loaded for as long as the channel lives, and takes the copies of map actors
 * out that the host says are gone. A copy is destroyed without any of the death code of its class (no
 * UnitDies): only what the class does when an actor ends play runs, which is its own bookkeeping.
 */
class FRTSNetClientWorld
{
	friend struct FRTSResumeStream;
public:
	// More classes than any match uses; beyond it nothing is loaded ahead.
	static constexpr int32 MaxHeldClasses = 2048;
	// Keys of removed copies kept for whoever reports them (the net smoke test).
	static constexpr int32 MaxRemovedKeysKept = 256;

	FRTSFeedbackCatalog Feedback;
	FRTSNetClientWorld();
	~FRTSNetClientWorld();

	/**
	 * @brief Validate the whole world message before any removal can affect a live copy.
	 * @param World Client world.
	 * @param Bytes Reliable message including the format byte.
	 * @param NumBytes Size of the supplied buffer.
	 * @param Objects Optional M2 snapshot queue.
	 * @param Squads Roster that must see death markers before slot retirement.
	 * @return False for a message that could not be read; nothing was done then.
	 */
	bool ReadMessage(UWorld& World, const uint8* Bytes, int32 NumBytes, struct FRTSNetClientObjectStates* Objects = nullptr,
	                 class FRTSNetClientSquads* Squads = nullptr);
	/** @brief Per frame: the copies of the host's runtime actors that wait for a class, glide or rise. */
	void Tick(UWorld& World);
	void NoteMapDeath(AActor& Actor);
	const FRTSNetClientRuntimeActors& GetRuntimeActors() const { return M_RuntimeActors; }

	int32 GetNumHeldClasses() const { return M_ClassHandles.Num(); }
	/** @return How many of the held classes are loaded now. */
	int32 GetNumLoadedClasses() const;
	const FRTSNetClientWorldStats& GetStats() const { return M_Stats; }
	/**
	 * @return True only while an actor of the map the host said is gone is being destroyed, with whatever it
	 * takes along: a watcher of destroyed actors can tell the host's removal from one this client made itself.
	 */
	bool GetIsRemovingMapActor() const { return bM_IsRemovingMapActor; }
	/** @return Level and name of the copies taken out so far, oldest first, the first MaxRemovedKeysKept. */
	const TArray<FRTSNetMapActorKey>& GetRemovedMapActorKeys() const { return M_RemovedKeys; }
	int32 GetNumWaitingMapActors() const { return M_WaitingMapActors.Num(); }

private:
	friend class FRTSNetReviewWorldTest;
	void FlushMapRecords(UWorld& World, const struct FRTSNetMapIds* Map);
	void QueuePoolSlot(const FRTSNetWorldRecord& Record);
	void ApplyPoolSlots(UWorld& World);
	TArray<FRTSNetWorldRecord> M_PendingPoolSlots;

	void LoadClassInUse(const FString& ClassPath);
	void RemoveMapActor(UWorld& World, const FRTSNetMapActorKey& Key);
	/** @return Found when this world holds a copy of that level and name, whatever became of it. */
	ERTSNetMapActorLookup TryRemoveMapActor(UWorld& World, const FRTSNetMapActorKey& Key);
	/** @brief Listens for levels that are added to the world, for the records that wait for theirs. */
	void WatchLevelsOf(UWorld& World);
	void OnLevelAddedToWorld(ULevel* Level, UWorld* World);
	void NoteRemoved(const FRTSNetMapActorKey& Key);
	void ReadRuntimeActorRecord(UWorld& World, const TArray<uint8>& Body, bool bWaitForMap);
	void SetMapActorOwner(UWorld& World, const FRTSNetMapActorKey& Key, uint8 OwningPlayer);

	// By class path; a handle keeps its class and what the class brings along in memory.
	TMap<FString, TSharedPtr<FStreamableHandle>> M_ClassHandles;
	FRTSNetClientWorldStats M_Stats;
	// The copies of what the host made during the match (expansions, mines, wrecks).
	FRTSNetClientRuntimeActors M_RuntimeActors;
	TArray<FRTSNetMapActorKey> M_BeforeMapIds;
	TArray<TPair<FRTSNetMapActorKey, uint8>> M_OwnersBeforeMapIds;
	FRTSNetWaitingMapActors M_WaitingMapActors;
	// Collapse can finish before the reliable removal arrives. Keep the original identity until then.
	TArray<TPair<FRTSNetMapActorKey, TWeakObjectPtr<AActor>>> M_MapDeaths;
	TArray<FRTSNetMapActorKey> M_RemovedKeys;
	// The world the waiting records are of, and the handler that tries them again.
	TWeakObjectPtr<UWorld> M_WaitingWorld;
	FDelegateHandle M_LevelAddedHandle;
	// With -RTSNetRetireRemovedMapActors: a removed copy is hidden and switched off instead of destroyed.
	bool bM_RetiresInsteadOfDestroys = false;
	bool bM_LoadsClassesAhead = true;
	bool bM_IsRemovingMapActor = false;
};
