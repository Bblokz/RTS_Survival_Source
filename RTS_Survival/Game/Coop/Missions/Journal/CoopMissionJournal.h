#pragma once

#include "CoreMinimal.h"

namespace CoopMissionWire
{
	// Runner and cellar rows share the original range. Moving group icons need independent lifetimes.
	constexpr uint32 FirstPatrolMarker = 129;
	constexpr uint32 LastPatrolMarker = FirstPatrolMarker + 3;
	// The runners' shared arrow, then a pool for attack columns (FCoopAttackMarkers).
	constexpr uint32 RunnerGroupMarker = LastPatrolMarker + 1;
	constexpr uint32 FirstAttackMarker = RunnerGroupMarker + 1;
	constexpr uint32 LastAttackMarker = FirstAttackMarker + 23;
	constexpr uint16 Schema = 2;
	constexpr int32 MaxPayload = 720;
	constexpr int32 MaxParts = 64;
	constexpr int32 MaxAssembly = 32768;
	constexpr int32 MaxCues = 64;
	constexpr uint32 MaxTime = MAX_int32;
	constexpr uint32 NormalRate = 1000;
	using FParts = TArray<TArray<uint8>>;
}

enum class ECoopRow : uint8
{
	Match = 1, Stage, Objective, Timer, Marker, Film, Loop, Grant, Cue, Remove
};

enum class ECoopPacket : uint8
{
	Full, Delta, Cue
};

enum class ECoopRead : uint8
{
	Waiting, Applied, NeedFull, Invalid, Busy
};

enum class ECoopStageState : uint8
{
	Dormant, Armed, Active, Completed, Failed
};

enum class ECoopResult : uint8
{
	Running, Relay, Rail, HQDestroyed
};

enum class ECoopHome : uint8
{
	Pending, Deployed, Mobile, Destroyed
};

/** @brief Use field names below for both local presentation and canonical little endian rows. */
struct FCoopRow
{
	ECoopRow Kind = ECoopRow::Match;
	uint32 Id = 1;
	// Fixed layouts by kind. Coordinates carry signed centimetres as two's complement.
	TArray<uint32> Fields;

	enum EMatch
	{
		Active, HostHQ, GuestHQ, Alarm, AlarmMs, Phase, Result, Reason, Tick, FinalRevision, Watermark, Discoveries, MatchSize
	};
	enum EPlate
	{
		Parent, Order, State, Visible, Title, Description, Progress, Target, PlateSize
	};
	enum ETimer
	{
		Stage, Start, Duration, Elapsed, Rate, Held, Deadline, TimerSize
	};
	enum EMarker
	{
		OwnerStage, Icon, Label, X, Y, AddressLow, AddressHigh, Incarnation, Policy, Expiry, MarkerSize
	};
	enum EFilm
	{
		FilmKey, FilmPhase, SubjectLow, SubjectHigh, Life, Begin, End, Skip, Votes, Segment, Subtitle, From, Until, FilmSize
	};
	enum ECue
	{
		Type, Asset, Speaker, Anchor, At, Expires, CueSize
	};
	enum EGrant
	{
		Recipient, GrantedAt, Reward, GrantSize
	};

	uint64 Key() const;
	bool Valid() const;
	uint32 DisplayElapsed(uint32 Now) const;
	bool operator==(const FCoopRow& Other) const = default;
};

using FCoopRows = TMap<uint64, FCoopRow>;

/** @brief Feed one W body at a time and publish only complete ordered transactions. */
struct FCoopMissionCodec
{
	ECoopPacket Kind = ECoopPacket::Full;
	uint32 Revision = 0;
	uint32 Base = 0;
	uint32 Transaction = 0;
	uint32 Stamp = 0;
	TArray<FCoopRow> Rows;

	bool Encode(CoopMissionWire::FParts& Out) const;
	/**
	 * @brief Bound reads to one W body before admitting it to the assembly buffer.
	 * @param Bytes Body including the schema envelope.
	 * @param Out Decoded part, usable only on success.
	 * @param Index Zero-based position.
	 * @param Count Total part count.
	 * @return True for one exactly consumed structurally valid part.
	 */
	static bool Decode(const TArray<uint8>& Bytes, FCoopMissionCodec& Out, uint8& Index, uint8& Count);
	static uint32 Digest(const FCoopRows& State);
};

/** @brief Retain across connections. Flush into an owned W queue before advancing the next step. */
class FCoopMissionJournal
{
public:
	bool Put(const FCoopRow& Row);
	void Remove(ECoopRow Kind, uint32 Id);
	void Exit(uint32 StageId);
	bool Cue(FCoopRow Row);
	bool Flush(uint32 Stamp, CoopMissionWire::FParts& Out);
	bool Full(CoopMissionWire::FParts& Out) const;
	uint32 Revision() const;
	const FCoopRows& Rows() const;

private:
	FCoopRows M_State;
	TSet<uint64> M_Dirty;
	TArray<FCoopRow> M_Live;
	uint32 M_Revision = 0;
	uint32 M_Stamp = 0;
	uint32 M_Sequence = 0;
};

/** @brief Keep one per viewer. A fresh reader on S7 restore seeds its playback watermark from Full. */
class FCoopMissionReader
{
public:
	ECoopRead Receive(const TArray<uint8>& Body);
	ECoopRead Gap();
	bool SeedSnapshot();
	bool Full(CoopMissionWire::FParts& Out) const;
	bool Fenced() const;
	uint32 Revision() const;
	const FCoopRows& Rows() const;
	TArray<FCoopRow> TakeLive(uint32 Now);

private:
	ECoopRead CueCapacity(int32 Incoming) const;
	ECoopRead Commit();
	ECoopRead Reject();
	FCoopRows M_State;
	CoopMissionWire::FParts M_Parts;
	FCoopMissionCodec M_Pending;
	TArray<TPair<uint32, FCoopRow>> M_Queue;
	uint32 M_Revision = 0;
	uint32 M_Sequence = 0;
	uint32 M_Stamp = 0;
	int32 M_Bytes = 0;
	bool bM_Repair = false;
	bool bM_Failed = false;
};
