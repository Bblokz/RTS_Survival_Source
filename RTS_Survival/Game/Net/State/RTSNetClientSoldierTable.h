// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "CoreMinimal.h"
#include "RTS_Survival/Units/Squads/Net/RTSNetSoldierState.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeQuantization.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadSlotId.h"

/** One soldier of the client's roster: a slot of a squad and the timeline its puppet is drawn from. */
struct FRTSNetClientSoldier
{
	FRTSNetSquadSlotId SlotId;
	uint16 ClassIndex = 0;
	uint32 JoinedGeneration = 0;
	bool bDeathPlayed = false;
	bool bDeathExpected = false;
	FRTSMoveTimeline Timeline;
	FRTSNetSoldierPresentation Presentation;
#if RTS_WITH_MAP_TESTS
	// A predicted course may start ahead of the frame being drawn.
	TArray<double> SmokeEntryTimes;
#endif
	// The soldier's puppet once it was built; set and read by the owner of the table only.
	TWeakObjectPtr<UObject> Puppet;
	// Host time of a prediction that must be jumped to, not walked to: a teleport or a new stay. The jump is
	// due in the frame whose render time reaches it.
	double JumpAtHostSeconds = 0.0;
	bool bHasJumpPending = false;
	// The puppet was not drawn from this timeline in the last frame (it is new): wherever it stands, it does
	// not walk from there.
	bool bJumpsAtNextDraw = true;
	// What the puppet was last drawn with, so that a soldier that stands still is not put in place every frame.
	FVector DrawnPosition = FVector::ZeroVector;
	float DrawnYawDegrees = 0.f;
	bool bWasDrawnMoving = false;
	bool bHasDrawn = false;
	// Local wall time before which building the puppet is not tried again after it failed.
	double NextBuildTryLocalSeconds = 0.0;
	// The roster says the soldier is not to be seen now: its puppet is neither built nor drawn.
	bool bIsHidden = false;
	// The owner hid the puppet for that; it shows it again with the first keyframe after the soldier's return.
	bool bIsPuppetHidden = false;
	// The roster generation that gave the slot this soldier or showed it again: a batch built under an older
	// one is of the slot's earlier use and not for this soldier.
	uint32 SinceGeneration = 0;
	// Batches in a row whose entry for this soldier was passed over although it is not hidden, and the local
	// time the first of them arrived (FRTSNetRosterResyncRule::GetIsPassedOverTooLong).
	int32 NumPassedOver = 0;
	double PassedOverSinceSeconds = 0.0;
	// An entry was taken over since the slot got this soldier or it was shown again.
	bool bHasTakenEntry = false;
};

/** Counters of the client's soldier table since the channel started. */
struct FRTSNetClientSoldierTableStats
{
	int64 BatchesRead = 0;
	// Batches whose bytes end inside an entry, or that came without a wire grid.
	int64 BatchesUnreadable = 0;
	// Batches read to their end with an entry for a slot the roster does not hold; not acknowledged.
	int64 BatchesWithUnknownSlot = 0;
	int64 EntriesRead = 0;
	int64 EntriesForUnknownSlot = 0;
	int64 PredictionsApplied = 0;
	int64 PredictionsStale = 0;
	int64 PredictionsRejected = 0;
	int64 PredictionsDroppedNeeded = 0;
	// Batches built under a roster message this side has not received yet: not read, not acknowledged.
	int64 BatchesAheadOfRoster = 0;
	// Entries passed over: for a hidden soldier, or built before the slot got the soldier it holds now.
	int64 EntriesOfEarlierRoster = 0;
	// Of those: for a soldier that is not hidden.
	int64 EntriesPassedOverNotHidden = 0;
	// Entries whose unit id names no squad slot at all; the batch is not acknowledged.
	int64 EntriesWithoutSlotId = 0;
	// Batches whose entries were all read and that hold more bytes behind the last: not acknowledged.
	int64 BatchesWithTrailingBytes = 0;
};

/**
 * @brief Client side: one timeline per soldier slot of the roster, and the reader of soldier movement batches.
 * A soldier is held from the roster message that fills its slot to the one that empties it; a movement entry for
 * a slot the roster does not hold is not kept, and its batch must not be acknowledged: the roster message is
 * still under way, or the soldier is gone. Not acknowledged, the host sends the soldiers of that batch again, so
 * a keyframe is never lost for good and never waits for a soldier that will not come.
 * Pure: the puppets belong to the owner.
 */
class FRTSNetClientSoldierTable
{
public:
	// A batch holds soldiers of a few squads next to each other; more unknown squads than this in one batch
	// are found in the batches that follow.
	static constexpr int32 MaxUnknownSquadsOfBatch = 8;

	/** @return False for a slot that is held already or an id that is no squad and slot. */
	bool AddSoldier(FRTSNetSquadSlotId SlotId, uint16 ClassIndex);
	/** @return Whether the slot was held. The index of the last soldier becomes the index of the removed one. */
	bool RemoveSoldier(FRTSNetSquadSlotId SlotId);

	/**
	 * @brief Reads the entries of one soldier movement batch into the timelines.
	 * @param BatchStampMs The host stamp of the batch's header: the time of every entry's first keyframe.
	 * @param bHasRenderTime Whether a frame was drawn from the timelines yet.
	 * @param RenderTime Host time of the frame drawn last.
	 * @param BatchGeneration The roster generation the batch was built under (FRTSNetRosterGeneration::FromWire).
	 * @param HeldGeneration How many roster messages this side received. A batch ahead of it is not read at
	 * all: what its slots mean is still under way, and the host sends its soldiers again.
	 * @return Whether the batch may be acknowledged: it was read to its end, its bytes end with its last entry
	 * and every entry was for a slot that is held. Entries for held slots are taken over either way, except for
	 * a hidden soldier and for a slot that got its soldier after the batch was built: those are passed over, the host does not wait for
	 * them (FRTSNetMoveSender ignores the acknowledgement of an entry of a unit's earlier stay).
	 */
	bool ReadMoveBatch(const uint8* EntryBytes, int32 NumEntryBytes, int32 NumEntries, const FRTSWirePositionGrid& Grid,
	                   uint32 BatchStampMs, bool bHasRenderTime, double RenderTime, int64 BatchGeneration = 0,
	                   uint32 HeldGeneration = 0);
	/**
	 * @return The squads of the last batch read that had an entry for a slot this side does not hold, each
	 * once, at most MaxUnknownSquadsOfBatch of them. Empty when that batch had none.
	 */
	/** @brief The local time batches arrive at from now on; only the passed-over rule reads it. */
	void SetLocalSeconds(const double NowLocalSeconds) { M_LocalSeconds = NowLocalSeconds; }
	/**
	 * @return Whether the last batch read passed over an entry of a soldier that is not hidden, and that
	 * soldier's entries have been passed over for too long (FRTSNetRosterResyncRule::GetIsPassedOverTooLong).
	 */
	bool GetHadSoldierPassedOverTooLong() const { return bM_HadSoldierPassedOverTooLong; }
	/**
	 * @brief Once per frame: looks for shown soldiers that took no entry yet and whose first passed-over entry
	 * is too old (FRTSNetRosterResyncRule::GetIsNeverTakenTooLong). Each is reported once per passed-over entry.
	 * Costs nothing while no soldier has a passed-over entry.
	 * @return Whether there was one.
	 */
	bool TakeHasSoldierNeverTakenTooLong(double NowLocalSeconds);
	TConstArrayView<uint32> GetUnknownSquadIdsOfLastBatch() const
	{
		return MakeArrayView(M_UnknownSquadIds, M_NumUnknownSquadIds);
	}

	/** @brief Forgets every keyframe: the clock went back to a new time base. The soldiers and puppets stay. */
	void ResetTimelines();

	int32 Num() const { return M_Soldiers.Num(); }
	FRTSNetClientSoldier& GetSoldier(const int32 Index) { return M_Soldiers[Index]; }
	const FRTSNetClientSoldier& GetSoldier(const int32 Index) const { return M_Soldiers[Index]; }
	/** @return INDEX_NONE for a slot that is not held. */
	int32 FindIndex(FRTSNetSquadSlotId SlotId) const;
	const FRTSNetClientSoldierTableStats& GetStats() const { return M_Stats; }

private:
	void ApplyPrediction(FRTSNetClientSoldier& Soldier, const FRTSMovePrediction& Prediction, bool bHasRenderTime,
	                     double RenderTime);
	void NoteUnknownSquad(uint32 SquadId);
	void NotePassedOver(FRTSNetClientSoldier& Soldier);
	/**
	 * @brief One entry of a batch that is in step with the roster: taken over by its soldier, or passed over.
	 * @return False when the entry names no slot this table holds.
	 */
	bool TakeEntry(FRTSNetUnitId UnitId, const FRTSMovePrediction& Prediction, int64 BatchGeneration, bool bHasRenderTime,
	               double RenderTime);

	TArray<FRTSNetClientSoldier> M_Soldiers;
	TMap<FRTSNetUnitId, int32> M_IndexOfSoldier;
	FRTSNetClientSoldierTableStats M_Stats;
	uint32 M_UnknownSquadIds[MaxUnknownSquadsOfBatch] = {};
	int32 M_NumUnknownSquadIds = 0;
	double M_LocalSeconds = 0.0;
	bool bM_HadSoldierPassedOverTooLong = false;
	// Some soldier that took no entry yet may have a passed-over entry: the frame's search has something to find.
	bool bM_HasSoldierToWatch = false;
};
