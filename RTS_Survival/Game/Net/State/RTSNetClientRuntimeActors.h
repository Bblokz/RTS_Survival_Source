// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderLines.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"

class AActor;
class UClass;
class UWorld;
struct FStreamableHandle;

/** Counters of a client's table of runtime actor copies. */
struct FRTSNetClientRuntimeActorStats
{
	int64 RecordsApplied = 0;
	// Records about an id this client holds nothing of, or of a kind it does not know.
	int64 RecordsRefused = 0;
	int64 PathsRefused = 0;
	int64 PathsTold = 0;
	int64 PathLoadsRequested = 0;
	int64 CopiesSpawned = 0;
	int64 CopiesRemoved = 0;
	// Actors the host took away again before this client had spawned its copy: never shown.
	int64 RemovedBeforeSpawn = 0;
	int64 StatesApplied = 0;
	// Spawns given up: the class finished loading without resolving, is not of the kind the record names, or the engine refused.
	int64 SpawnsGivenUp = 0;
	// The longest a spawn waited for its class, in seconds.
	double LongestSpawnWaitSeconds = 0.0;
};

/**
 * @brief Client side: the copies of the actors the host made during the match (expansions, turrets, walls,
 * mines, wrecks, crates, trenches). Reads the runtime actor records, loads what they name in the background,
 * spawns each copy when its class is there, shows every state the host tells and takes the copy away on the
 * host's word.
 * - A copy is the game's own class, spawned here, marked as host-driven before its BeginPlay runs
 *   (FRTSNetHostDrivenCopy): the class's own client gates keep it from playing the game.
 * - A copy is never killed: it is destroyed, with no death code.
 * - A spawn waits for its class until loading completes; the newest state told meanwhile is the one
 *   the copy starts with.
 * Per frame it touches only the copies that wait, glide or rise; a client with nothing going on pays one test.
 */
class FRTSNetClientRuntimeActors
{
	friend struct FRTSResumeStream;
public:
	static constexpr double MaxLookWaitSeconds = 20.0;
	// A copy that is told to be on its way glides to each new place over the time between two words, at most this.
	static constexpr double MaxGlideSeconds = 0.3;
	static constexpr int32 MaxHeldPaths = 4096;

	FRTSNetClientRuntimeActors();
	~FRTSNetClientRuntimeActors();

	/** @brief Carries out one record that was read (not a MapActorOwner record: that is the world's). */
	void Apply(UWorld& World, const FRTSNetRuntimeActorRecordData& Record, double NowSeconds);
	void Tick(UWorld& World, double NowSeconds, float DeltaSeconds);

	const FRTSNetClientRuntimeActorStats& GetStats() const { return M_Stats; }
	AActor* FindEventTarget(uint32 Id, bool& bGone, bool& bExpected) const;
	int32 GetNumCopies() const { return M_Copies.Num(); }
	int32 GetNumBusy() const { return M_BusyIds.Num(); }
	/** @brief For logs: every copy that stands, with its id, kind and the state it shows. */
	void ForEachCopy(TFunctionRef<void(const AActor& Copy, uint32 Id, ERTSNetRuntimeActorKind Kind,
	                                   const FRTSNetRuntimeActorState& State)> Visit) const;

private:
	struct FCopy
	{
		TWeakObjectPtr<AActor> Actor;
		ERTSNetRuntimeActorKind Kind = ERTSNetRuntimeActorKind::None;
		uint32 ClassNumber = 0;
		// The newest state the host told.
		FRTSNetRuntimeActorState State;
		double ToldSeconds = 0.0;
		double LastStateSeconds = 0.0;
		bool bIsSpawned = false;
		bool bWasGivenUp = false;
		// The newest state is not (fully) shown yet: an asset it names is still loading.
		bool bHasStateToShow = false;
		bool bHasShownProof = false;
		bool bIsGliding = false;
		bool bIsAdvancing = false;
		FTransform GlideFrom = FTransform::Identity;
		double GlideStartSeconds = 0.0;
		double GlideSeconds = 0.0;
	};

	void ApplySpawned(UWorld& World, const FRTSNetRuntimeActorRecordData& Record, double NowSeconds);
	void ApplyState(UWorld& World, const FRTSNetRuntimeActorRecordData& Record, double NowSeconds);
	void TellPath(uint32 Number, const FString& Text);
	UObject* FindLoaded(uint32 Number) const;
	void TrySpawn(UWorld& World, uint32 Id, FCopy& Copy, double NowSeconds);
	void ShowState(UWorld& World, FCopy& Copy, const FRTSNetRuntimeActorState* PreviousState, bool bIsFirstState,
	               double NowSeconds);
	void Remove(UWorld& World, uint32 Id);
	void MarkBusy(uint32 Id);
	static bool GetIsBusy(const FCopy& Copy);

	TMap<uint32, FString> M_Paths;
	// A handle keeps what it loaded in memory for the match.
	TMap<uint32, TSharedPtr<FStreamableHandle>> M_PathHandles;
	FRTSOrderLines M_OrderLines;
	TMap<uint32, FCopy> M_Copies;
	uint32 M_LargestToldId = 0;
	// Copies that wait for their class or an asset, glide or rise: the only ones a frame looks at.
	TArray<uint32> M_BusyIds;
	FRTSNetClientRuntimeActorStats M_Stats;
};
