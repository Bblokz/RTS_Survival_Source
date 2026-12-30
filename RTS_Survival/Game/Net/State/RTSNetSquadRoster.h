// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadSlotId.h"

/**
 * @brief The slot numbers of one squad. A soldier keeps its number for as long as it is in the squad; a death
 * leaves a gap, a reinforcement gets a number that was never used. Only a squad that has used every number takes
 * an old one again, and then only one whose soldier the client was told is gone and that has been free for
 * ReuseWaitSeconds: a movement batch of the old soldier that is still under way must not move the new one.
 * Pure.
 */
struct FRTSNetRosterSlots
{
	// No unreliable batch is still under way this long after it was sent.
	static constexpr double ReuseWaitSeconds = 10.0;

	/**
	 * @param BlockedMask Slots the receiver still holds the old soldier of: never handed out.
	 * @return False when the squad has no free slot now; OutSlot is not to be used then.
	 */
	bool TryTake(double NowSeconds, uint32 BlockedMask, uint8& OutSlot);
	/** @return Whether the slot was taken. */
	bool Free(uint8 Slot, double NowSeconds);

	uint32 GetLiveMask() const { return M_LiveMask; }
	bool GetIsLive(const uint8 Slot) const
	{
		return Slot < FRTSNetSquadSlotId::MaxSlots && (M_LiveMask & (1u << Slot)) != 0;
	}
	int32 GetNumLive() const { return FMath::CountBits(M_LiveMask); }
	int32 GetNumEverTaken() const { return M_NumEverTaken; }

private:
	double M_FreedAtSeconds[FRTSNetSquadSlotId::MaxSlots] = {};
	uint32 M_LiveMask = 0;
	int32 M_NumEverTaken = 0;
};

/** How a client finds its copy of a squad the host names. */
struct FRTSNetRosterSquadKey
{
	// True: a squad placed in the map, which both sides loaded under the same actor name. False: a squad the
	// host spawned during the match, which the engine replicates to the client under a net id.
	bool bIsMapName = false;
	uint64 NetId = 0;
	FString MapName;
};

/** What one roster record says about one squad: who it is and which slots hold which soldier class. */
struct FRTSNetRosterSquadState
{
	uint32 SquadId = 0;
	// Bit N: slot N holds a soldier.
	uint32 LiveMask = 0;
	// Bit N: the soldier of slot N is not to be seen now (inside a vehicle or building, held for training). It
	// keeps its slot; no movement is sent for it. Only bits of LiveMask.
	uint32 HiddenMask = 0;
	// Index into the class table of the roster stream, for the slots of LiveMask.
	uint16 ClassOfSlot[FRTSNetSquadSlotId::MaxSlots] = {};
	// The key and the owner are only sent with the first record of a squad.
	bool bHasIdentity = false;
	FRTSNetRosterSquadKey Key;
	uint8 OwningPlayer = 0;
};

/** What changed between two states of one squad's slots. A slot whose class changed is in both masks. */
struct FRTSNetRosterDiff
{
	uint32 AddedMask = 0;
	uint32 RemovedMask = 0;

	static FRTSNetRosterDiff Make(uint32 OldMask, const uint16* OldClassOfSlot, uint32 NewMask,
	                              const uint16* NewClassOfSlot);
};

enum class ERTSNetRosterRecordKind : uint8
{
	// A soldier class gets its index in the class table: index, then the class path.
	ClassDefined = 1,
	// The whole slot list of one squad.
	Squad = 2,
	SquadRemoved = 3,
	// A squad that was placed in the map no longer exists on the host, by its actor name: the client removes
	// the copy it loaded with the map. Sent for every such squad, whether the client was told its id or not.
	MapSquadRemoved = 4,
	// The client forgets every squad, slot and class it was told of: the whole roster follows. It carries the
	// roster generation of its message, which the client takes over: the two sides count from the same number
	// again, however they came apart.
	Reset = 5
};

struct FRTSNetRosterRecord
{
	ERTSNetRosterRecordKind Kind = ERTSNetRosterRecordKind::SquadRemoved;
	uint32 ClassIndex = 0;
	FString ClassPath;
	// For SquadRemoved only the id is set.
	FRTSNetRosterSquadState Squad;
	// For MapSquadRemoved.
	FString MapName;
	// For Reset: the roster generation of the message the record is in.
	uint32 Generation = 0;
};

/**
 * @brief A roster message on the wire: the payload of one reliable RPC of the state channel. Byte 0 is
 * FormatVersion, then records back to back until the bytes end:
 * - class: 0x01, class index, length of the path in bytes, the path as UTF-8;
 * - squad: 0x02, squad id, flags (bit 0: identity follows, bit 1: the key is a map name), with identity the
 *   owning player (one byte) and the key (a map name as length and UTF-8, or a net id), then the mask of live
 *   slots, the mask of hidden slots (only bits of the live mask) and, for every live slot from the lowest, its
 *   class index;
 * - squad removed: 0x03, squad id;
 * - map squad removed: 0x04, length of the map name in bytes, the name as UTF-8;
 * - reset: 0x05, the roster generation of this message.
 * Every number but the kind, the flags and the owner is written like a unit id (FRTSNetUnitIdWire): seven bits
 * per byte, lowest first. A squad of six soldiers whose client knows it already takes 11 bytes.
 * Format 2 added the mask of hidden slots and the records 0x04 and 0x05. Format 3 added the generation to 0x05.
 * A message is at most MaxMessageBytes, so the engine sends it as one bunch in one packet.
 */
struct FRTSNetRosterWire
{
	static constexpr uint8 FormatVersion = 3;
	static constexpr int32 MaxMessageBytes = 900;
	static constexpr int32 MaxClassPathBytes = 400;
	static constexpr int32 MaxMapNameBytes = 255;
	static constexpr uint32 MaxClassIndex = 0xFFFF;

	static void Begin(TArray<uint8>& OutMessage);
	/** @return False when the record does not fit MaxBytes or cannot be written; the message is as it was. */
	static bool TryAppendClass(TArray<uint8>& InOutMessage, uint32 ClassIndex, const FString& ClassPath,
	                           int32 MaxBytes = MaxMessageBytes);
	static bool TryAppendSquad(TArray<uint8>& InOutMessage, const FRTSNetRosterSquadState& Squad,
	                           int32 MaxBytes = MaxMessageBytes);
	static bool TryAppendSquadRemoved(TArray<uint8>& InOutMessage, uint32 SquadId, int32 MaxBytes = MaxMessageBytes);
	static bool TryAppendMapSquadRemoved(TArray<uint8>& InOutMessage, const FString& MapName,
	                                     int32 MaxBytes = MaxMessageBytes);
	/** @param Generation The roster generation of the message the record goes into. */
	static bool TryAppendReset(TArray<uint8>& InOutMessage, uint32 Generation, int32 MaxBytes = MaxMessageBytes);

	/**
	 * @brief Reads a whole message that came off the network. Never reads past NumBytes.
	 * @return False for another format version, bytes that end inside a record or a value out of range;
	 * OutRecords is empty then.
	 */
	static bool TryRead(const uint8* Bytes, int32 NumBytes, TArray<FRTSNetRosterRecord>& OutRecords);
};

/** Counters of the host's roster for one client. */
struct FRTSNetHostRosterStats
{
	int64 MessagesBuilt = 0;
	int64 MessageBytesBuilt = 0;
	int64 ClassRecords = 0;
	int64 SquadRecords = 0;
	int64 RemovedRecords = 0;
	// Soldiers that got no slot: the squad had none free, or the class path cannot be written.
	int64 SoldiersRefused = 0;
	int64 SlotsReused = 0;
	int64 SquadIdsReused = 0;
	int64 MapSquadRemovedRecords = 0;
	int64 ResetRecords = 0;
	// Times the client asked for the whole roster again and got it.
	int64 FullResends = 0;
};

/**
 * @brief Host side, one per client: which squads that client is told of, under which id, and which soldier class
 * stands in which slot of each; and what of that the client was sent. BuildMessage writes what the client does
 * not know yet, the whole slot list of every squad that changed, and counts it as sent: the caller must send
 * every message it builds, reliably and in order.
 * Squad ids are per client and small: the id of a removed squad is handed out again once the client was told of
 * the removal and FRTSNetRosterSlots::ReuseWaitSeconds have passed.
 * Pure: squads are named by their id, soldiers by squad and slot.
 */
class FRTSNetHostRoster
{
public:
	/** @return The id of the squad for this client; zero when none is free. */
	uint32 AddSquad(const FRTSNetRosterSquadKey& Key, uint8 OwningPlayer, double NowSeconds,
	                bool bTrackMergeSlots = false);
	/** @return The reliable roster generation that last revealed this Merge slot, or zero when absent. */
	uint32 GetMergeSlotGeneration(FRTSNetSquadSlotId Slot) const;
	uint32 GetMergeSquadGeneration(uint32 SquadId) const;
	/** @return The first sent Merge row's generation or the latest real reset, zero while a reset is owed. */
	uint32 GetLastMergeResetGeneration() const { return bM_OwesReset ? 0 : M_MergeAnchorGeneration; }
	void RemoveSquad(uint32 SquadId, double NowSeconds);

	/**
	 * @param ClassPath Path name of the soldier's class, as both sides can load it.
	 * @return False when the soldier got no slot; OutSlot is not to be used then.
	 */
	bool TryAddSoldier(uint32 SquadId, const FString& ClassPath, double NowSeconds, uint8& OutSlot);
	void RemoveSoldier(uint32 SquadId, uint8 Slot, double NowSeconds);
	/** @brief States whether the soldier of a taken slot is not to be seen now. It keeps its slot either way. */
	void SetSoldierHidden(uint32 SquadId, uint8 Slot, bool bIsHidden);
	/** @brief A squad of the map that no longer exists on the host; the client is told once, by name. */
	void AddRemovedMapSquad(const FString& MapName);
	/**
	 * @brief The client lost track (it could not read a message): everything counts as unsent again, and the
	 * next message starts with a reset record. The caller takes every soldier out of the movement sender, so
	 * each starts anew once its slot went out again.
	 */
	void RequestFullResend();

	/** @return Whether the client was sent that this slot holds the soldier it holds now. */
	bool GetIsSlotSent(uint32 SquadId, uint8 Slot) const;
	/** @return GetIsSlotSent, and the soldier is shown and the client was told so: its movement may be sent. */
	bool GetIsSlotSentShown(uint32 SquadId, uint8 Slot) const;
	uint32 GetSentShownMask(uint32 SquadId) const;
	bool GetHasSquad(const uint32 SquadId) const { return M_Squads.Contains(SquadId); }
	uint32 GetLiveMask(uint32 SquadId) const;
	bool GetHasUnsent() const;

	/**
	 * @brief Writes the records the client is owed, as many as fit: a reset first, then classes, removals and
	 * squads, so that a record never names something a later record of the stream defines.
	 * @return False when nothing was owed; OutMessage is empty then.
	 */
	bool BuildMessage(TArray<uint8>& OutMessage, double NowSeconds, int32 MaxBytes = FRTSNetRosterWire::MaxMessageBytes);

	int32 GetNumSquads() const { return M_Squads.Num(); }
	int32 GetNumClasses() const { return M_ClassPaths.Num(); }
	const FRTSNetHostRosterStats& GetStats() const { return M_Stats; }
	/** @return How many messages were built for this client: the generation a soldier batch of now is built under. */
	uint32 GetGeneration() const { return M_Generation; }

private:
	struct FSquad
	{
		FRTSNetRosterSquadKey Key;
		FRTSNetRosterSlots Slots;
		uint16 ClassOfSlot[FRTSNetSquadSlotId::MaxSlots] = {};
		// The slots the client holds, as the last record of this squad said.
		uint32 SentMask = 0;
		// Slots whose soldier is not to be seen now, and what the last record of this squad said of that.
		uint32 HiddenMask = 0;
		uint32 SentHiddenMask = 0;
		uint8 OwningPlayer = 0;
		bool bIsIdentitySent = false;
	};

	struct FFreedSquadId
	{
		uint32 SquadId = 0;
		double RemovalSentAtSeconds = 0.0;
		bool bIsRemovalSent = false;
	};

	/** @return The index of the class in the table; INDEX_NONE for a path that cannot be sent. */
	int32 FindOrAddClass(const FString& ClassPath);
	// The parts of BuildMessage, in the order of the stream. Each answers false when a record did not fit.
	bool AppendOwedResetAndClasses(TArray<uint8>& InOutMessage, int32 MaxBytes, int32& InOutNumRecords);
	bool AppendOwedRemovals(TArray<uint8>& InOutMessage, double NowSeconds, int32 MaxBytes, int32& InOutNumRecords);
	bool AppendOwedSquads(TArray<uint8>& InOutMessage, int32 MaxBytes, int32& InOutNumRecords);
	static bool GetIsUnsent(const FSquad& Squad)
	{
		return not Squad.bIsIdentitySent || Squad.SentMask != Squad.Slots.GetLiveMask()
			|| Squad.SentHiddenMask != Squad.HiddenMask;
	}

	struct FMergeSlots
	{
		uint32 SquadGeneration = 0;
		uint32 Generation[FRTSNetSquadSlotId::MaxSlots] = {};
	};
	// Allocated only for opted-in squads; sent generations come from the existing reliable stream.
	TMap<uint32, FMergeSlots> M_MergeSlots;
	uint32 M_MergeAnchorGeneration = 0;
	TMap<uint32, FSquad> M_Squads;
	TArray<FString> M_ClassPaths;
	TMap<FString, int32> M_IndexOfClassPath;
	// Ids of removed squads: first owed to the client as a removal, then waiting to be handed out again.
	TArray<FFreedSquadId> M_FreedSquadIds;
	// Names of squads of the map that no longer exist, in the order they were handed in.
	TArray<FString> M_RemovedMapSquadNames;
	FRTSNetHostRosterStats M_Stats;
	int32 M_NumClassesSent = 0;
	int32 M_NumRemovedMapSquadsSent = 0;
	uint32 M_NextNeverUsedSquadId = FRTSNetSquadSlotId::FirstSquadId;
	// Counts the messages built; see FRTSNetRosterGeneration.
	uint32 M_Generation = 0;
	bool bM_OwesReset = false;
};

/** One thing a roster message changed on the client, in the order to carry it out. */
struct FRTSNetRosterChange
{
	enum class EKind : uint8
	{
		SquadAdded,
		SlotRemoved,
		SlotAdded,
		// The soldier of a slot is not to be seen from now on, or is to be seen again. A slot that is added
		// hidden is first added, then hidden.
		SlotHidden,
		SlotShown,
		SquadRemoved,
		// A squad of the map no longer exists on the host: MapName is its actor name, the other values unset.
		MapSquadRemoved
	};

	EKind Kind = EKind::SquadAdded;
	uint32 SquadId = 0;
	uint8 Slot = 0;
	uint16 ClassIndex = 0;
	FString MapName;
};

/** Counters of the client's roster. */
struct FRTSNetClientRosterStats
{
	int64 MessagesApplied = 0;
	int64 MessagesRefused = 0;
	// Squad records without identity for a squad this client was never told of; passed over.
	int64 SquadRecordsWithoutIdentity = 0;
	int64 SlotsAdded = 0;
	int64 SlotsRemoved = 0;
	int64 SquadsRemoved = 0;
	int64 SlotsHidden = 0;
	int64 SlotsShown = 0;
	int64 MapSquadsRemoved = 0;
	int64 Resets = 0;
};

/**
 * @brief Client side: the squads the host named, the slots of each and the class table, as the roster messages
 * built them up. ApplyMessage takes a message over whole or not at all and says what changed, slot by slot.
 * Pure.
 */
class FRTSNetClientRoster
{
public:
	/**
	 * @param OutChanges What the message changed, appended in the order to carry it out.
	 * @return False for a message that could not be read; nothing changed then.
	 */
	bool ApplyMessage(const uint8* Bytes, int32 NumBytes, TArray<FRTSNetRosterChange>& OutChanges);

	const FRTSNetRosterSquadState* FindSquad(const uint32 SquadId) const { return M_Squads.Find(SquadId); }
	bool GetHasSlot(uint32 SquadId, uint8 Slot) const;
	bool GetIsSlotHidden(uint32 SquadId, uint8 Slot) const;
	/** @return Null for an index the host did not define. */
	const FString* FindClassPath(int32 ClassIndex) const;
	const TMap<uint32, FRTSNetRosterSquadState>& GetSquads() const { return M_Squads; }
	int32 GetNumClasses() const { return M_ClassPaths.Num(); }
	const FRTSNetClientRosterStats& GetStats() const { return M_Stats; }
	/** @return The roster generation the last reset record carried; zero before the first. */
	uint32 GetLastResetGeneration() const { return M_LastResetGeneration; }

private:
	void ApplyRecord(const FRTSNetRosterRecord& Record, TArray<FRTSNetRosterChange>& OutChanges);
	void ApplySquadRecord(const FRTSNetRosterSquadState& Record, TArray<FRTSNetRosterChange>& OutChanges);
	void ApplySquadRemoved(uint32 SquadId, TArray<FRTSNetRosterChange>& OutChanges);
	void ApplyHiddenMask(FRTSNetRosterSquadState& Squad, uint32 NewHiddenMask, TArray<FRTSNetRosterChange>& OutChanges);
	void ApplyReset(uint32 Generation, TArray<FRTSNetRosterChange>& OutChanges);

	TMap<uint32, FRTSNetRosterSquadState> M_Squads;
	// By class index; an empty path is an index the host did not define.
	TArray<FString> M_ClassPaths;
	FRTSNetClientRosterStats M_Stats;
	uint32 M_LastResetGeneration = 0;
};
