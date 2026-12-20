// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventSender.h"
#include "UObject/ObjectKey.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSchedule.h"

struct FRTSNetStateKey
{
	uint64 Address = 0;
	ERTSNetEventType Type = ERTSNetEventType::Look;
	uint8 Field = 0;

	FRTSNetStateKey(const uint64 InAddress, const ERTSNetEventType InType, const uint8 InField)
		: Address(InAddress), Type(InType), Field(InField)
	{
	}

	explicit FRTSNetStateKey(const FRTSNetEvent& Event)
		: Address(Event.Address.Key()), Type(Event.Type), Field(Event.SubKey())
	{
	}

	bool operator==(const FRTSNetStateKey& Other) const
	{
		return Address == Other.Address && Type == Other.Type && Field == Other.Field;
	}

	friend uint32 GetTypeHash(const FRTSNetStateKey& Key)
	{
		return HashCombineFast(GetTypeHash(FRTSNetSourceKey{Key.Address}), (uint32(Key.Type) << 8) | Key.Field);
	}
};

/** @brief Keep the latest value per mount, soldier or individual Look field until its own batch is confirmed. */
class FRTSNetStateSender
{
	friend struct FRTSResumeStream;
	friend class FRTSNetAimPollRetryTest;
public:
	bool Set(const FRTSNetEvent& Event, bool* bDeferredTurn = nullptr);
	void BeginPoll(uint32 Stamp);
	void MarkChanged(FRTSNetAddress Address, bool bHealth);
	void SetView(const FRTSNetMoveWatchRule& View) { M_View = View; }
	void FinishMountSampling() { bM_MountsClosed = true; }
	void RequestFinalAim() { bM_FinalAim = true; }
	bool MountSamplingClosed() const { return bM_MountsClosed; }
	bool PollSoldiersNow() const { return bM_ReadSoldiers; }
	/**
	 * @brief Keep the latest presentation values and track source lifetime at the owning pass cadence.
	 * @param Actor Live host source.
	 * @param Address Per-connection identity.
	 * @param bSquadPass True for controllers visited only alongside the soldiers.
	 * @return Whether to use the carrier instead of sending independent soldier movement.
	 */
	bool Poll(const AActor& Actor, FRTSNetAddress Address, bool bSquadPass = false);
	void EndPoll();
	static bool Seated(const FRTSNetEvent& Event);
	void Forget(FRTSNetAddress Address);
	void MarkAllDirty();
	/** @brief Drop every retained value, so the next poll reads all living sources from scratch. */
	void Restart();
	void Prepare(const FRTSNetEventFrame& Frame);
	bool HasDue(ERTSNetBatchEntryKind Kind) const
	{
		const int32 Index = int32(Kind) - FirstStateKind;
		return Index >= 0 && Index <= LastStateKind - FirstStateKind && M_Cursor[Index] < M_Due[Index].Num();
	}
	bool Stage(ERTSNetBatchEntryKind Kind, FRTSNetMoveBatchWriter& Writer);
	void Commit(uint16 Number, FRTSNetEventStats& Stats);
	void ReleaseBatchSlot(uint16 Number);
	void NoteBatchesAcked(const FRTSNetAckedBatches& Acked);
	int32 Waiting() const;

private:
	struct FRow
	{
		FRTSNetEvent Value;
		uint64 Revision = 0;
		uint32 LastStamp = 0;
		uint16 Batch = 0;
		bool bSent = false;
		bool bDirty = true;
		bool bInRing = false;
		bool bDue = false;
	};

	struct FSent
	{
		FRTSNetStateKey Key;
		uint64 Revision;
	};
	struct FSlot
	{
		TArray<FSent> Keys;
		uint16 Number = 0;
	};

	struct FSource
	{
		FObjectKey Identity;
		FRTSNetAddress Address;
		uint32 Pass = 0;
		uint32 LastLookMs = 0;
		uint32 LastSlowMs = 0;
		uint32 LastMountMs = 0;
		bool bSeated = false;
		uint32 NextDiscoveryMs = 0;
		bool bSquadCadence = false;
		int32 ComponentCount = 0;
		// First successful handler per field, stored one-based so zero means unsupported.
		uint8 Readers[uint8(ERTSNetLookField::Count)] = {};
		bool bChanged = true;
		bool bHealthDirty = true;
		bool bActiveMount = true;
		bool bMounts = true;
		uint64 LastLook[uint8(ERTSNetLookField::Count)] = {};
		uint64 LastStance = 0;
		uint64 LastAim[8] = {};
	};
	FRTSNetMoveWatchRule M_View;
	bool bM_MountsClosed = false;
	bool bM_FinalAim = false;
	void ReadFields(const AActor& Actor, FSource& Source, bool bDiscover);
	bool ReadSoldier(const AActor& Actor, FSource& Source);
	TMap<FRTSNetSourceKey, FSource> M_Sources;
	uint32 M_Pass = 0;
	uint32 M_LastSoldierPassMs = 0;
	bool bM_ReadSoldiers = false;
	void PollLook(const AActor& Actor, FRTSNetAddress Address, ERTSNetLookField Field, FSource& Source);
	bool SetShortState(const FRTSNetEvent& Event, uint64& LastValue);
	bool PollMounts(const AActor& Actor, FSource& Source);
	void FinishSlot(uint16 Number, bool bAck);
	// A late ACK can confirm any transmission of this revision, never a replacement.
	uint64 M_NextRevision = 0;
	TSet<FRTSNetStateKey> M_Dirty;
	TMap<FRTSNetStateKey, FRow> M_Rows;
	TArray<FRTSNetStateKey> M_Staged;
	// Each batch only scans keys that can go on its wire.
	static constexpr int32 FirstStateKind = int32(ERTSNetBatchEntryKind::SoldierState);
	static constexpr int32 LastStateKind = int32(ERTSNetBatchEntryKind::Look);
	// Only advance over accepted rows. A refused batch must stage the same keys on retry.
	int32 M_Cursor[LastStateKind - FirstStateKind + 1] = {};
	int32 M_StagedKind = 0;
	int32 M_StagedEnd = 0;
	TArray<FRTSNetStateKey> M_Due[LastStateKind - FirstStateKind + 1];
	FSlot M_Ring[FRTSNetSentBatchRing::Capacity];
	uint32 M_Stamp = 0;
};
