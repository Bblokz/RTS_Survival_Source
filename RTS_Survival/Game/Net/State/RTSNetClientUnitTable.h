// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"

/** What a look at "is the unit's actor there" changed for a unit of the client's table. */
enum class ERTSNetClientBindChange : uint8
{
	None,
	// The actor is there for the first time, or again: the owner sets it up as a puppet.
	Bound,
	// The actor is gone; the unit waits for it again and is dropped when it stays away.
	Lost
};

/** One unit the host sent movement for. */
struct FRTSNetClientUnit
{
	FRTSNetUnitId UnitId;
	FRTSMoveTimeline Timeline;
	// The unit's actor once it was found; set and read by the owner of the table only.
	TWeakObjectPtr<UObject> BoundObject;
	// Local time since which the unit has no actor.
	double UnboundSinceSeconds = 0.0;
	// Host time of a prediction that must be jumped to, not driven to: a teleport or a new stay. The jump is
	// due in the frame whose render time reaches it.
	double JumpAtHostSeconds = 0.0;
	bool bHasJumpPending = false;
	// The copy was not drawn from this timeline in the last frame (new actor, engine moved it): wherever it is,
	// it is not driven from there.
	bool bJumpsAtNextDraw = true;
	bool bIsBound = false;
	bool bWasEverBound = false;
};

/** Counters of the client's unit table since the channel started. */
struct FRTSNetClientUnitTableStats
{
	int64 PredictionsApplied = 0;
	int64 PredictionsStale = 0;
	int64 PredictionsRejected = 0;
	// Applied, but the timeline lost a keyframe the drawn moment still needed.
	int64 PredictionsDroppedNeeded = 0;
	int64 UnitsBound = 0;
	int64 UnitsLost = 0;
	// Units dropped because their actor did not come back, and units that never had an actor and were pushed
	// out by newer ones.
	int64 UnitsExpired = 0;
	int64 UnitsPushedOut = 0;
};

/**
 * @brief Client side: the timeline of every unit the host sent movement for, by unit id. A prediction for an id
 * whose actor is not there yet (its spawn is still under way) is kept under the id and drawn once the actor is
 * found. It is kept however long that takes: the host counts the prediction as delivered, and for a standing
 * unit it is the only one that ever comes. Only when more than MaxUnitsNeverBound such units wait is the one
 * that waits longest dropped. A unit whose actor was there and went away (it was destroyed) is dropped after
 * UnboundExpirySeconds.
 * Pure: whether an actor is there is told by the owner.
 */
struct FRTSNetClientUnitTable
{
	static constexpr double UnboundExpirySeconds = 5.0;
	static constexpr int32 MaxUnitsNeverBound = 512;

	/**
	 * @brief Takes a prediction into the unit's timeline; a unit that is not held yet is added without an actor.
	 * @param bHasRenderTime Whether a frame was drawn from the timelines yet.
	 * @param RenderTime Host time of the frame drawn last. Without one the prediction's own first time is used.
	 * @param NowSeconds Local time, for the expiry of a unit that is added.
	 * @return What the timeline made of it; RejectedInvalid also for an id that names no unit.
	 */
	ERTSPredictionApplyResult ApplyPrediction(FRTSNetUnitId UnitId, const FRTSMovePrediction& Prediction,
	                                          bool bHasRenderTime, double RenderTime, double NowSeconds);

	/**
	 * @brief The owner looked for the unit's actor.
	 * @param bIsActorThere Whether the actor exists now.
	 * @return Bound when the actor was not there at the last look and is now, Lost for the reverse.
	 */
	ERTSNetClientBindChange NoteActorLookup(int32 UnitIndex, bool bIsActorThere, double NowSeconds);

	/**
	 * @return How many units were dropped: those whose actor went away longer than UnboundExpirySeconds ago, and
	 * the longest waiting of those that never had one beyond MaxUnitsNeverBound.
	 */
	int32 RemoveExpired(double NowSeconds);

	/** @brief Forgets every keyframe: the clock went back to a new time base. The units and their actors stay. */
	void ResetTimelines();

	int32 Num() const { return M_Units.Num(); }
	FRTSNetClientUnit& GetUnit(const int32 UnitIndex) { return M_Units[UnitIndex]; }
	const FRTSNetClientUnit& GetUnit(const int32 UnitIndex) const { return M_Units[UnitIndex]; }
	/** @return INDEX_NONE for an id that is not held. */
	int32 FindUnitIndex(FRTSNetUnitId UnitId) const;
	int32 GetNumNeverBound() const { return M_NumNeverBound; }
	const FRTSNetClientUnitTableStats& GetStats() const { return M_Stats; }

private:
	void RemoveUnitAt(int32 UnitIndex);

	TArray<FRTSNetClientUnit> M_Units;
	int32 M_NumNeverBound = 0;
	TMap<FRTSNetUnitId, int32> M_IndexOfUnit;
	FRTSNetClientUnitTableStats M_Stats;
};
