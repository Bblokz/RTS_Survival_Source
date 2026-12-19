// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeQuantization.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientUnitTable.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"

class AActor;
class UWorld;
struct FRTSHostClockEstimate;

/** Counters of the client's side of the movement stream, for logs and the net smoke test. */
struct FRTSNetClientUnitsStats
{
	int64 MoveBatchesRead = 0;
	// Batches that could not be read: no wire grid, another protocol version, or bytes that end inside an entry.
	int64 MoveBatchesRefused = 0;
	int64 EntriesRead = 0;
	// Entries for an id that names no unit; passed over, the rest of their batch is read.
	int64 EntriesWithoutUnit = 0;
	// Times a copy was taken off its attach parent because the host moves it by keyframes again.
	int64 Detached = 0;
	// Draws that put the copy in place at once (first draw, teleport, new stay) instead of moving it there.
	int64 Jumps = 0;
	// Units drawn from their timeline in the last frame, and units whose actor is there but that the engine
	// moves (attached on the host) or that have no keyframe yet.
	int32 NumDrawn = 0;
	int32 NumNotDrawn = 0;
	int32 NumWithoutActor = 0;
	// Times a puppet's chassis was found simulating again and was made kinematic once more.
	int64 PhysicsSwitchedOffAgain = 0;
	// Unit frames drawn past the end of a prediction of a moving unit: its last position was held.
	int64 DrawnPastLastKeyframe = 0;
};

/**
 * @brief Client side of the movement stream: reads the entries of movement batches into the unit table, finds
 * the actor of each unit by its id, turns that actor into a puppet (nothing on the client may move it but this)
 * and once per frame puts every puppet where its timeline says it is at the render time.
 * Only ever used by the client's ARTSNetStateChannel.
 */
class FRTSNetClientUnits
{
	friend struct FRTSResumeStream;
public:
	/**
	 * @brief The host's wire values, as they arrived with the channel actor.
	 * @return False when they give no grid or are of another protocol version: no movement is read then.
	 */
	bool SetWireSetup(const FRTSNetWireSetup& Setup);
	bool GetCanReadMovement() const { return M_Grid.GetIsInitialized(); }
	/** @brief The actor that calls Tick: it is made to tick after every aircraft drawn, see SetUpPuppet. */
	void SetTickOwner(AActor* TickOwner) { M_TickOwner = TickOwner; }

	/**
	 * @brief Reads the entries of one movement batch into the timelines.
	 * @param BatchStampMs The host stamp of the batch's header: the time of every entry's first keyframe.
	 * @param NowLocalSeconds The local wall clock, for the expiry of units without an actor.
	 * @return False when the batch could not be read to its end. Such a batch must not be acknowledged: the host
	 * takes an acknowledged batch for delivered.
	 */
	bool ReadMoveBatch(const uint8* EntryBytes, int32 NumEntryBytes, int32 NumEntries, uint32 BatchStampMs,
	                   double NowLocalSeconds);

	/**
	 * @brief Once per frame, before anything is drawn: finds actors, keeps them puppets and moves them.
	 * Asks the clock for the render time, which only the drawing code may do; not before a unit is held.
	 */
	void Tick(UWorld& World, FRTSHostClockEstimate& HostClock, double NowLocalSeconds, bool bHasEvents = false);

	/** @return Whether a frame was drawn yet, and the host time it was drawn at. */
	bool GetHasRenderTime() const { return bM_HasRenderTime; }
	double GetRenderHostSeconds() const { return M_RenderHostSeconds; }
	/** @return Whether the actor was moved from its timeline in the last frame. */
	bool GetIsDrawn(const AActor* Actor) const;

	const FRTSNetClientUnitsStats& GetStats() const { return M_Stats; }
	const FRTSNetClientUnitTable& GetTable() const { return M_Table; }

private:
	AActor* FindActorOfUnit(UWorld& World, FRTSNetClientUnit& Unit) const;
	/** @brief Stops everything on the client's copy that would move it by itself. */
	void SetUpPuppet(AActor& Actor) const;
	/**
	 * @brief A copy the host moves by keyframes again (its movement replication is off) that still hangs on
	 * another actor is taken off it: with the movement replication the engine also stopped sending what the
	 * pawn is attached to, so the client may never hear that it came loose.
	 */
	void DetachWhenHostLetGo(AActor& Actor);
	void KeepPuppet(AActor& Actor);
	/** @param bJumps Put in place at once, physics state included; else moved there as a kinematic body moves. */
	void DrawUnit(AActor& Actor, const FRTSMoveSample& Sample, bool bJumps) const;

	FRTSNetClientUnitTable M_Table;
	FRTSWirePositionGrid M_Grid;
	FRTSNetClientUnitsStats M_Stats;
	// Actors moved in the last frame; a small list that is only searched by the smoke test.
	TArray<TWeakObjectPtr<const AActor>> M_DrawnActors;
	// The actor whose tick draws the units; it is made to tick after every aircraft it draws.
	TWeakObjectPtr<AActor> M_TickOwner;
	double M_RenderHostSeconds = 0.0;
	// The epoch of the host's time base the timelines are on.
	uint8 M_ClockEpoch = 0;
	bool bM_HasClockEpoch = false;
	bool bM_HasRenderTime = false;
};
