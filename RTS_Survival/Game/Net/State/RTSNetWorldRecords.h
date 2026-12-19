// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

enum class ERTSNetWorldRecordKind : uint8
{
	// The host uses, or is about to use, actors of this class: the client loads it in the background and keeps
	// it loaded, so that an actor of it arrives without the engine loading the class first.
	ClassInUse = 1,
	// An actor that was placed in the map no longer exists on the host, by its level and actor name: the client takes the
	// copy it loaded with the map out of its picture. For map actors the engine does not replicate; a squad of
	// the map goes by the roster instead (ERTSNetRosterRecordKind::MapSquadRemoved).
	MapActorRemoved = 2,
	// A record about an actor the host made during the match, or about the owner of a map actor: its body is
	// FRTSNetRuntimeActorWire's, which this layer carries and does not read.
	RuntimeActor = 3,
	PoolSlot = 4,
	ObjectState = 5,
	DeathExpected = 6,
	MissionState = 7,
	CoopSupplyBay = 8
};

// A missing actor differs from an empty standing stump. Start is signed for growth before the first login.
struct FRTSNetPoolSlot
{
	int32 Index = 0;
	int32 Generation = 0;
	int32 Amount = 0;
	int64 StartMs = 0;
	static constexpr int32 Destroyed = -1;
};

struct FRTSNetWorldRecord
{
	ERTSNetWorldRecordKind Kind = ERTSNetWorldRecordKind::ClassInUse;
	// ClassInUse: the path name of the class, as both sides can load it. MapActorRemoved: the actor's name.
	FString Text;
	// MapActorRemoved: the package name of the level the actor was placed in, without the prefix of a play
	// session in the editor. Empty for the persistent level.
	FString LevelPackage;
	FRTSNetPoolSlot Slot;
	uint64 Address = 0;
	uint16 Version = 0;
	uint8 Facet = 0;
	uint8 Generation = 0;
	// RuntimeActor: the record's body.
	TArray<uint8> Body;
};

/**
 * Which actor of the map: two levels of one world (sublevels, level instances) may each hold an actor of the
 * same name, so the name alone names none of them.
 */
struct FRTSNetMapActorKey
{
	// Empty for the persistent level, see FRTSNetWorldRecord::LevelPackage.
	FString LevelPackage;
	FString ActorName;

	bool operator==(const FRTSNetMapActorKey& Other) const
	{
		return ActorName == Other.ActorName && LevelPackage == Other.LevelPackage;
	}
};

/**
 * @brief A world message on the wire: the payload of one reliable RPC of the state channel. Byte 0 is
 * FormatVersion, then records back to back until the bytes end:
 * - class in use: 0x01, length of the path in bytes, the path as UTF-8;
 * - map actor removed: 0x02, length of the level's package name in bytes (zero: the persistent level), that
 *   name as UTF-8, length of the actor name in bytes, the name as UTF-8;
 * - runtime actor: 0x03, length of the body in bytes, the body (FRTSNetRuntimeActorWire).
 * - pool slot (format 5) uses the map key then index, generation, amount + 1 and zigzag host start ms.
 * - object state (introduced in format 6) uses address, facet, version16, optional soldier generation, length and bytes.
 * - 0x06 precedes a live removal or wreck with its expected Death address. Absent for pre-join removals.
 * - 0x07 mission and 0x08 bay use the same length and body framing as runtime actors.
 * Format 2 added the level to a removed map actor, format 3 runtime actors and format 4 line changes and component poses.
 * A length is written like a unit id (FRTSNetUnitIdWire): seven bits per byte, lowest first.
 * A message is at most MaxMessageBytes, so the engine sends it as one bunch in one packet. Reliable order keeps line changes behind their layouts.
 */
struct FRTSNetWorldRecordWire
{
	static constexpr uint8 FormatVersion = 7;
	static constexpr int32 MaxMessageBytes = 900;
	static constexpr int32 MaxClassPathBytes = 400;
	static constexpr int32 MaxActorNameBytes = 255;
	static constexpr int32 MaxLevelNameBytes = 400;
	// As FRTSNetRuntimeActorWire::MaxBodyBytes: with its kind and length a body always fits a message.
	static constexpr int32 MaxBodyBytes = 800;

	static void Begin(TArray<uint8>& OutMessage);
	/**
	 * @param LevelPackage Only written for a removed map actor; empty for the persistent level.
	 * @return False when the record does not fit MaxBytes or cannot be written; the message is as it was.
	 */
	static bool TryAppend(TArray<uint8>& InOutMessage, ERTSNetWorldRecordKind Kind, const FString& Text,
	                      int32 MaxBytes = MaxMessageBytes, const FString& LevelPackage = FString());
	/**
	 * @brief Preserve the payload kind across live and snapshot publication.
	 * @param InOutMessage Current W message.
	 * @param Body Encoded payload.
	 * @param MaxBytes Remaining message limit.
	 * @param Kind Runtime actor, mission or bay.
	 * @return False for an empty body, one over MaxBodyBytes or one that does not fit MaxBytes; the message is
	 * as it was.
	 */
	static bool TryAppendBody(TArray<uint8>& InOutMessage, const TArray<uint8>& Body, int32 MaxBytes = MaxMessageBytes,
		ERTSNetWorldRecordKind Kind = ERTSNetWorldRecordKind::RuntimeActor);
	/** @return The longest text a record of this kind may carry, in bytes of UTF-8; zero for an unknown kind. */
	static int32 GetMaxTextBytes(ERTSNetWorldRecordKind Kind);
	/** @return Whether the text can be sent in a record of this kind at all: not empty and not too long. */
	static bool GetIsWritable(ERTSNetWorldRecordKind Kind, const FString& Text);
	/**
	 * @return Whether a class path off the network is one a client loads ahead: a Blueprint class of the game's
	 * own content ("/Game/...", ending in "_C"). Anything else is not asked of the loader.
	 */
	static bool GetIsLoadableClassPath(const FString& ClassPath);

	/**
	 * @brief Reads a whole message that came off the network. Never reads past NumBytes.
	 * @return False for another format version, an unknown record kind, an empty text or bytes that end inside
	 * a record; OutRecords is empty then.
	 */
	static bool TryRead(const uint8* Bytes, int32 NumBytes, TArray<FRTSNetWorldRecord>& OutRecords);
};

/** Counters of the host's world records for one client. */
struct FRTSNetHostWorldRecordStats
{
	int64 MessagesBuilt = 0;
	int64 MessageBytesBuilt = 0;
	int64 ClassRecords = 0;
	int64 MapActorRemovedRecords = 0;
	int64 RuntimeActorRecords = 0;
	int64 ObjectBytes = 0;
	int64 RuntimeActorRecordBytes = 0;
	// Texts that can never be sent (empty, or longer than a record holds); passed over.
	int64 RecordsRefused = 0;
};

/** What a client found when it looked for the copy of a map actor the host says is gone. */
enum class ERTSNetMapActorLookup : uint8
{
	// The actor's level is not in the world (yet): a streaming level may still bring it.
	LevelNotLoaded,
	// The level is there and holds no actor of that name: this client has no copy (any more).
	ActorNotFound,
	Found
};

/**
 * @brief Client side: the removal records whose level was not loaded when they came, kept for the moment a
 * level is added to the world. Only those: a record whose level is there and whose actor is not has nothing
 * to wait for, and keeping it would fill the list with records that can never be carried out.
 * At most MaxWaiting are kept; a record beyond that is counted and lost. Pure.
 */
class FRTSNetWaitingMapActors
{
public:
	static constexpr int32 MaxWaiting = 256;

	/** @return Whether the record is kept now (or was kept already). Never for a level that is loaded. */
	bool KeepIfLevelMissing(const FRTSNetMapActorKey& Key, ERTSNetMapActorLookup Lookup);

	int32 Num() const { return M_Keys.Num(); }
	const FRTSNetMapActorKey& Get(const int32 Index) const { return M_Keys[Index]; }
	void RemoveAt(const int32 Index) { M_Keys.RemoveAt(Index, 1, EAllowShrinking::No); }
	/** @return Records that found the list full. */
	int64 GetNumDropped() const { return M_NumDropped; }

private:
	TArray<FRTSNetMapActorKey> M_Keys;
	int64 M_NumDropped = 0;
};

/**
 * @brief Host side, one per client: the classes that client is told are in use and the map actors it is told
 * are gone, each once, in the order they were handed in. BuildMessage writes what the client was not sent yet
 * and counts it as sent: the caller must send every message it builds, reliably.
 * A client that joins late starts with an empty list of its own, so it is told everything that still holds.
 * Pure.
 */
class FRTSNetHostWorldRecords
{
	friend struct FRTSResumeStream;
public:
	bool AddCoop(const ERTSNetWorldRecordKind Kind, const TArray<uint8>& Body)
	{
		if ((Kind != ERTSNetWorldRecordKind::MissionState && Kind != ERTSNetWorldRecordKind::CoopSupplyBay)
			|| Body.IsEmpty() || Body.Num() > FRTSNetWorldRecordWire::MaxBodyBytes)
		{
			return false;
		}
		FRTSNetWorldRecord& Record = M_Records.AddDefaulted_GetRef();
		Record.Kind = Kind;
		Record.Body = Body;
		return true;
	}

	/** @return Whether the class was new for this client. */
	bool AddClassInUse(const FString& ClassPath);
	/**
	 * @param LevelPackage See FRTSNetWorldRecord::LevelPackage; empty for the persistent level.
	 * @return Whether the actor was new for this client. The same name in another level is another actor.
	 */
	bool AddRemovedMapActor(const FString& ActorName, const FString& LevelPackage = FString());
	/**
	 * @brief Translate growth elapsed before login into the joining channel's clock.
	 * @param Pools Match snapshots of all changed spots.
	 * @param HostSeconds Current channel time.
	 * @param WorldSeconds Current game time for the growth timers.
	 */
	void CollectPools(const class FRTSNetPoolSlots& Pools, double HostSeconds, double WorldSeconds);
	void ExpectDeath(uint64 Address);
	void AddObjectState(FRTSNetWorldRecord Record);
	bool HasPendingSoldierDeaths() const
	{
		return M_PendingSoldierDeaths > 0;
	}
	/**
	 * @brief Takes a runtime actor record in, behind everything handed in before: the order of these records
	 * is the order the client carries them out in.
	 * @return False for a body that can never be sent (empty or over the limit); it is counted as refused.
	 */
	bool AddRuntimeActorRecord(const TArray<uint8>& Body);
	/** @return Records taken in and not yet written into a message. */
	int32 GetNumUnsent() const { return M_Records.Num() - M_NumSent; }

	bool GetHasUnsent() const { return M_NumSent < M_Records.Num(); }
	/**
	 * @brief Writes the records the client is owed, oldest first, as many as fit.
	 * @return False when nothing was owed; OutMessage is empty then.
	 */
	bool BuildMessage(TArray<uint8>& OutMessage, int32 MaxBytes = FRTSNetWorldRecordWire::MaxMessageBytes);

	int32 GetNumClasses() const { return M_ClassPaths.Num(); }
	int32 GetNumRemovedMapActors() const { return M_RemovedMapActorNames.Num(); }
	const FRTSNetHostWorldRecordStats& GetStats() const { return M_Stats; }

private:
	bool Add(ERTSNetWorldRecordKind Kind, const FString& Text, const FString& LevelPackage, TSet<FString>& InOutKnown);

	TArray<FRTSNetWorldRecord> M_Records;
	TSet<FString> M_ClassPaths;
	// Level and name of every removed map actor handed in.
	TSet<FString> M_RemovedMapActorNames;
	FRTSNetHostWorldRecordStats M_Stats;
	uint64 M_PoolRevision = 0;
	int32 M_NumSent = 0;
	int32 M_PendingSoldierDeaths = 0;
};
