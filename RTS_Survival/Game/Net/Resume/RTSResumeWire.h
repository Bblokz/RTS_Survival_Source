#pragma once

#include "RTSFreezeGuard.h"
#include "../State/RTSNetWorldRecords.h"

// Integration supplies these ERTSControl aliases in the shared enum. No local numeric assignments.
namespace RTSResumeWire
{
	constexpr auto PlannedDrop = ERTSControl::ResumePlannedDrop;
	constexpr auto Life = ERTSControl::Life;
	constexpr auto Pause = ERTSControl::PauseState;
	constexpr auto Rights = ERTSControl::Rights;
	constexpr auto Begin = ERTSControl::SnapshotBegin;
	constexpr auto Part = ERTSControl::SnapshotPart;
	constexpr auto Receipt = ERTSControl::SnapshotReceipt;
	constexpr auto Applied = ERTSControl::SectionApplied;
	constexpr auto Replace = ERTSControl::ReplaceSection;
	constexpr auto End = ERTSControl::SnapshotEnd;
	constexpr auto Complete = ERTSControl::SnapshotApplied;
	constexpr auto Inventory = ERTSControl::ResumeInventory;
	constexpr auto Mission = ERTSNetWorldRecordKind::MissionState;
	constexpr int32 Sections = 6;
	constexpr int32 MaxBytes = 8 * 1024 * 1024;
	constexpr uint32 Window = 16;
	constexpr int32 PartHeader = 4 + 1 + 1 + 4 + 4;
	constexpr int32 Chunk = FRTSControlPacket::MaxPayload - PartHeader;
	constexpr int32 HashChars = 64;
	constexpr int32 MaxRow = 65535;
	constexpr int32 RowHeader = 1 + 8 + 2;
	constexpr int32 Slice = 64;
}

enum class ERTSSnapshotSection : uint8
{
	Identity, World, Results, Units, Private, Poses
};

enum class ERTSApplyResult : uint8
{
	Waiting, Applied, Invalid
};

struct FRTSSectionSummary
{
	uint32 Rows = 0, Bytes = 0;
	FString Digest;
	uint32 Parts() const
	{
		return (Bytes + RTSResumeWire::Chunk - 1) / RTSResumeWire::Chunk;
	}
};

/** @brief Manifest bytes bind every ready report to the same frozen simulation cut. */
struct FRTSSnapshotManifest
{
	uint32 Id = 0, Round = 0, Epoch = 0;
	FRTSFrozenCut Cut;
	FString Setup;
	FRTSSectionSummary Sections[RTSResumeWire::Sections];
	FRTSStartWire Encode() const;
	bool Decode(FRTSStartWire& Body);
	FRTSStartWire Proof() const;
};

struct FRTSSectionCursor
{
	uint8 Section = 0, Pass = 0;
	uint32 Next = 0;
	bool bStarted = false, bEnded = false, bComplete = false;
	FRTSSnapshotManifest Manifest;
	const FRTSSectionSummary& Current() const
	{
		return Manifest.Sections[Section];
	}
	FRTSStartWire Prefix() const;
	bool AcceptPrefix(FRTSStartWire& Body) const;
	void Advance();
};
