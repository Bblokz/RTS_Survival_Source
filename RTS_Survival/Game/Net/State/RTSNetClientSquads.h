// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetAddress.h"

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeQuantization.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSoldierTable.h"
#include "RTS_Survival/Game/Net/State/RTSNetHeldSoldierBatches.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/Net/State/RTSNetRosterResync.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadRoster.h"

class AActor;
class ASquadController;
class ASquadUnit;
class UClass;
class UWorld;
struct FRTSHostClockEstimate;
struct FStreamableHandle;

/** Counters of the client's side of the squad stream, for logs and the net smoke test. */
struct FRTSNetClientSquadsStats
{
	int64 RosterMessagesRead = 0;
	int64 RosterMessagesRefused = 0;
	int64 PuppetsBuilt = 0;
	int64 PuppetsRemoved = 0;
	// Tries to build a puppet that gave no soldier; tried again later.
	int64 PuppetBuildsFailed = 0;
	// Class paths of the host that gave no soldier class on this PC.
	int64 ClassesNotFound = 0;
	// Draws that put a puppet in place at once (first draw, teleport, new stay) instead of moving it there.
	int64 Jumps = 0;
	// As of the last frame: soldiers with a puppet, puppets put in place, and soldiers without a puppet by
	// what they wait for.
	int32 NumPuppets = 0;
	int32 NumDrawn = 0;
	int32 NumWaitingForSquad = 0;
	int32 NumWaitingForClass = 0;
	int32 NumWaitingForKeyframe = 0;
	// Soldiers the roster holds as not to be seen now.
	int32 NumHidden = 0;
	// Wall time spent building puppets, in all and in the frame that spent most.
	double PuppetBuildSeconds = 0.0;
	double MaxPuppetBuildSecondsInFrame = 0.0;
	// Copies of squads of the map removed because the host said the squad no longer exists.
	int64 MapSquadsRemoved = 0;
	int64 RosterResets = 0;
	int64 RosterRequestsSent = 0;
	// Soldier batches that hold no entry behind their generation byte: not read, not acknowledged.
	int64 MoveBatchesTooShort = 0;
	// Batches that arrived ahead of their roster message and were read once it was there.
	int64 HeldBatchesRead = 0;
	// Kept batches dropped because their stamp is of another time base of the host than the clock's.
	int64 HeldBatchesOfOtherClock = 0;
	// Times the roster was asked for because a shown soldier's entries were passed over for too long.
	int64 RosterAskedForPassedOver = 0;
};

/**
 * @brief Client side of the squad stream: takes the host's roster messages, keeps one timeline per soldier slot
 * (FRTSNetClientSoldierTable), builds a local puppet soldier for every slot in the client's copy of the squad
 * and once per frame puts every puppet where its timeline says it is, with the speed its animation reads.
 * A puppet is built through ASquadController::SpawnHostDrivenSoldierPuppet once the client has the squad's
 * actor, the soldier's class and a first keyframe, and removed without any death when its slot leaves the roster.
 * Only ever used by the client's ARTSNetStateChannel.
 */
class FRTSNetClientSquads
{
	friend struct FRTSResumeStream;
public:
	// Wall time one frame spends on building puppets before it leaves the rest for the next frame: a joining
	// client gets every squad of the match at once. The first puppet of a frame is always built.
	static constexpr double PuppetBuildBudgetSeconds = 0.002;

	/**
	 * @brief The host's wire values, as they arrived with the channel actor.
	 * @return False when they give no grid or are of another protocol version: no movement is read then.
	 */
	bool SetWireSetup(const FRTSNetWireSetup& Setup);

	/**
	 * @brief Takes one roster message over: new squads and slots are held from now, and the puppets of slots
	 * that left are removed at once.
	 * @return False for a message that could not be read; nothing changed then.
	 */
	bool ReadRosterMessage(const uint8* Bytes, int32 NumBytes);

	/**
	 * @brief Reads the entries of one soldier movement batch into the timelines. A batch that is ahead of the
	 * roster is kept (FRTSNetHeldSoldierBatches) and read by the roster message it waits for.
	 * @return Whether the batch may be acknowledged, see FRTSNetClientSoldierTable::ReadMoveBatch. Never for
	 * a batch that was kept: the host sends its soldiers again, and that answer is acknowledged.
	 */
	bool ReadMoveBatch(const uint8* EntryBytes, int32 NumEntryBytes, int32 NumEntries, uint32 BatchStampMs, uint8 ClockEpoch = 0);
	/**
	 * @brief The local wall clock for what is read between two frames. Tick sets it every frame; anything else
	 * that sets it is a test without a world.
	 */
	/**
	 * @brief The time base the host clock runs on now (the header of every batch names its own). A new one
	 * voids every keyframe and every batch that was kept. Tick calls it once the clock has a sample.
	 */
	void NoteClockEpoch(uint8 ClockEpoch);
	/**
	 * @brief Asks for the roster when a shown soldier took no entry and had one passed over too long ago
	 * (FRTSNetClientSoldierTable::TakeHasSoldierNeverTakenTooLong). Tick calls it every frame.
	 */
	void CheckSoldiersNeverTaken(double NowLocalSeconds);
	void SetLocalSeconds(const double NowLocalSeconds)
	{
		M_LastTickLocalSeconds = NowLocalSeconds;
		M_Table.SetLocalSeconds(NowLocalSeconds);
	}

	/**
	 * @brief Whether the client must ask the host for the whole roster again now (FRTSNetRosterResyncRule).
	 * @param NowLocalSeconds The local wall clock.
	 * @return True at most once per FRTSNetRosterResyncRule::MinRequestIntervalSeconds; the caller sends the request.
	 */
	bool TryTakeRosterRequest(double NowLocalSeconds);
	/**
	 * @return Whether this side is destroying a squad of the map right now because the host said it is gone;
	 * what is destroyed meanwhile is that squad and the soldiers it takes along.
	 */
	bool GetIsRemovingMapSquad() const { return M_MapSquadBeingRemoved.IsValid(); }

	/**
	 * @brief Once per frame, before anything is drawn: builds the puppets that can be built and moves them all.
	 * Asks the clock for the render time, which only the drawing code may do; not before a soldier is held.
	 * @param NowLocalSeconds The local wall clock; the same value the frame's other drawing code gave the clock.
	 */
	void Tick(UWorld& World, FRTSHostClockEstimate& HostClock, double NowLocalSeconds);

	/** @return Whether a frame was drawn yet, and the host time it was drawn at. */
	bool GetHasRenderTime() const { return bM_HasRenderTime; }
	double GetRenderHostSeconds() const { return M_RenderHostSeconds; }
	/** @return Whether the actor is a puppet this side built for a slot of the host's roster. */
	bool GetIsPuppet(const AActor* Actor) const;
	void DrawPresentation(double Now);
	/** @brief Squads and their bars go along with the soldiers just drawn; nothing else moves them on a guest. */
	void FollowSoldiers(float DeltaSeconds) const;
	// Stage 2 delays the roster reveal until the crew climb-out completes.
	static void HoldShowUntil(const AActor& Squad, double HostSeconds);
	void ExpectDeath(uint64 UnitId);
	bool LostExpectedBody(const uint64 Id) const { return M_AbsentDeaths.Contains(Id); }
	void ConsumeAbsentDeath(const uint64 Id) { M_AbsentDeaths.RemoveSingleSwap(Id); }
	void NoteDeath(FRTSNetAddress Address, const AActor* Actor);

	const FRTSNetClientSquadsStats& GetStats() const { return M_Stats; }
	/** @brief Supply a launch location for a hidden soldier who has no movement samples.
	 * @param World Joined game world.
	 * @param Event Validated trace trigger for this render time.
	 */
	void AnchorHiddenWeapon(UWorld& World, const struct FRTSNetEvent& Event);
	bool ClassFailed(const uint16 ClassIndex) const
	{
		const auto* const Entry = M_Classes.Find(ClassIndex);
		return Entry && Entry->bHasFailed;
	}
	const FRTSNetClientSoldierTable& GetTable() const { return M_Table; }
	const FRTSNetClientRoster& GetRoster() const { return M_Roster; }
	uint32 GetRosterGeneration() const { return M_RosterGeneration; }
	/** @return The shown generation on the host-anchored reliable stream, or zero before binding or during repair. */
	uint32 GetMergeSlotGeneration(FRTSNetSquadSlotId Slot) const;
	/** @return The reliable stream's generation lower bound, or zero before receipt or while repair is pending. */
	uint32 GetMergeAnchorGeneration() const;
	bool HasMergeRosterAnchor() const { return GetMergeAnchorGeneration() != 0; }
	const FRTSNetHeldSoldierBatches& GetHeldBatches() const { return M_HeldBatches; }
	/** @return The client's copy of the squad as far as it was found; null otherwise. */
	ASquadController* FindSquadActor(uint32 SquadId) const;

private:
	friend class FRTSNetReviewWorldTest;
	friend class FRTSNetSoldierPresentationTest;
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
	friend class FRTSNetRuntimeSquadOwnerTest;
#endif
	/**
	 * @brief Keep the controller and its first visible soldier on the same side while bindings catch up.
	 * @param Squad Controller resolved by the host's network GUID.
	 * @param State Initial identity from the soldier roster.
	 * @param Match Current world session, if installed.
	 * @return Cached controller or null to retry on a later frame.
	 */
	ASquadController* CacheRuntimeSquad(ASquadController& Squad, const FRTSNetRosterSquadState& State,
		const struct FRTSMatchStart* Match);

	struct FSquadRow
	{
		TWeakObjectPtr<ASquadController> Squad;
		// Local wall time before which the map is not searched for the squad again.
		double NextSearchLocalSeconds = 0.0;
	};

	struct FSoldierClass
	{
		TWeakObjectPtr<UClass> Class;
		// Keeps the class loaded for as long as the roster may name it.
		TSharedPtr<FStreamableHandle> LoadHandle;
		bool bHasFailed = false;
	};

	ASquadController* FindOrResolveSquad(UWorld& World, uint32 SquadId, double NowLocalSeconds);
	/** @return The soldier class of a class index once it is loaded; null while it loads or when it gave none. */
	UClass* FindOrLoadClass(uint16 ClassIndex);
	void FinishClassLoad(FSoldierClass& SoldierClass, UClass* LoadedClass);
	/** @brief Removes the puppet of a soldier whose slot left the roster; no death, no report to the squad. */
	void RemovePuppet(FRTSNetSquadSlotId SlotId, struct FRTSNetDeathLedger* Ledger = nullptr);
	/** @return The soldier's puppet, built now when it can be. */
	ASquadUnit* FindOrBuildPuppet(UWorld& World, FRTSNetClientSoldier& Soldier, const FRTSMoveSample& Sample,
	                              double NowLocalSeconds, double& InOutBuildSeconds);
	/** @brief Carries out one change of a roster message. */
	void AddPresentationSlot(FRTSNetSquadSlotId SlotId, uint16 ClassIndex);
	void DiscardUnusedResetPoses(const FRTSNetRosterChange& Change);
	void ApplyRosterChange(const FRTSNetRosterChange& Change);
	/** @brief The soldier of a slot went out of sight or came back: its puppet is hidden, its keyframes are void. */
	void SetSoldierHidden(FRTSNetSquadSlotId SlotId, bool bIsHidden);
	static void SetPuppetHidden(FRTSNetClientSoldier& Soldier, ASquadUnit& Puppet, bool bIsHidden);
	/** @brief Destroys the copies of squads of the map that the host said no longer exist. */
	void RemoveMapSquads(UWorld& World);
	/** @brief Stops everything on the puppet that would move it by itself. */
	static void SetUpPuppet(ASquadUnit& Puppet);
	void DrawPuppet(ASquadUnit& Puppet, FRTSNetClientSoldier& Soldier, const FRTSMoveSample& Sample);
	/** @brief Reads a batch that is not ahead of the roster, and tells the resync rule what it found. */
	bool ReadBatchInStep(const uint8* EntryBytes, int32 NumEntryBytes, int32 NumEntries, uint32 BatchStampMs,
	                     int64 BatchGeneration);
	/** @brief After a roster message: reads the kept batches that message was awaited by, oldest first. */
	void ReadHeldBatches();

	FRTSNetClientRoster M_Roster;
	FRTSNetClientSoldierTable M_Table;
	// Only the slots still alive at a reliable roster reset may recover an acknowledged pose.
	struct FResetPose
	{
		uint16 ClassIndex;
		FRTSNetSoldierTarget Target;
	};
	TMap<uint64, FResetPose> M_ResetPoses;
	// Reliable expectation passed a slot that never finished building before removal.
	TArray<uint64> M_AbsentDeaths;
	TMap<uint32, FSquadRow> M_SquadRows;
	TMap<uint16, FSoldierClass> M_Classes;
	FRTSWirePositionGrid M_Grid;
	FRTSNetClientSquadsStats M_Stats;
	// Kept between messages so that reading one allocates nothing once it has run a few times.
	TArray<FRTSNetRosterChange> M_Changes;
	// Actor names of squads of the map the host said no longer exist; removed in the next frame.
	TArray<FString> M_MapSquadsToRemove;
	TWeakObjectPtr<AActor> M_MapSquadBeingRemoved;
	FRTSNetRosterResyncRule::FClientState M_RosterResync;
	FRTSNetHeldSoldierBatches M_HeldBatches;
	// The local wall clock of the last frame, for what is read between two frames.
	double M_LastTickLocalSeconds = 0.0;
	// How many roster messages arrived, read or not: the roster generation this side is at
	// (FRTSNetRosterGeneration).
	uint32 M_RosterGeneration = 0;
	double M_RenderHostSeconds = 0.0;
	// The epoch of the host's time base the timelines are on.
	uint8 M_ClockEpoch = 0;
	bool bM_HasClockEpoch = false;
	bool bM_HasRenderTime = false;
};
