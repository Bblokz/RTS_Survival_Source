// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetMoveBatch.h"

namespace RTSNetMoveBatchPrivate
{
	constexpr double MillisecondsPerSecond = 1000.0;
	// Byte offsets of the header fields.
	constexpr int32 EpochOffset = 0;
	constexpr int32 StampOffset = 1;
	constexpr int32 NumberOffset = 5;
	constexpr int32 CountOffset = 7;
	constexpr int32 KindOffset = 8;
	constexpr int32 StampBytes = 4;
	constexpr int32 NumberBytes = 2;
	constexpr int32 BitsPerByte = 8;

	void WriteLittleEndian(uint8* Destination, const uint32 Value, const int32 NumBytes)
	{
		for (int32 Index = 0; Index < NumBytes; ++Index)
		{
			Destination[Index] = static_cast<uint8>(Value >> (Index * BitsPerByte));
		}
	}

	uint32 ReadLittleEndian(const uint8* Source, const int32 NumBytes)
	{
		uint32 Value = 0;
		for (int32 Index = 0; Index < NumBytes; ++Index)
		{
			Value |= static_cast<uint32>(Source[Index]) << (Index * BitsPerByte);
		}
		return Value;
	}
}

uint32 FRTSNetMoveBatch::MakeHostStampMs(const double HostSeconds)
{
	if (not FMath::IsFinite(HostSeconds) || HostSeconds <= 0.0)
	{
		return 0;
	}
	// Whole milliseconds, rounded down: a stamp is never later than the time it was made at.
	const uint64 Milliseconds = static_cast<uint64>(HostSeconds * RTSNetMoveBatchPrivate::MillisecondsPerSecond);
	return static_cast<uint32>(Milliseconds);
}

double FRTSNetMoveBatch::GetHostSeconds(const uint32 HostStampMs)
{
	return static_cast<double>(HostStampMs) / RTSNetMoveBatchPrivate::MillisecondsPerSecond;
}

int32 FRTSNetMoveBatch::GetBatchesAhead(const uint16 Number, const uint16 From)
{
	return static_cast<int16>(static_cast<uint16>(Number - From));
}

void FRTSNetMoveBatchWriter::Begin(const uint8 ClockEpoch, const uint32 HostStampMs, const uint16 BatchNumber,
                                   const ERTSNetBatchEntryKind EntryKind)
{
	using namespace RTSNetMoveBatchPrivate;
	// Keeps the memory of the batch before.
	M_Payload.SetNumUninitialized(FRTSNetMoveBatch::HeaderBytes, EAllowShrinking::No);
	M_NumEntries = 0;
	uint8* const Header = M_Payload.GetData();
	Header[EpochOffset] = ClockEpoch;
	WriteLittleEndian(Header + StampOffset, HostStampMs, StampBytes);
	WriteLittleEndian(Header + NumberOffset, BatchNumber, NumberBytes);
	Header[CountOffset] = 0;
	Header[KindOffset] = static_cast<uint8>(EntryKind);
}

bool FRTSNetMoveBatchWriter::TryAppendEntry(const uint8* EntryBytes, const int32 NumEntryBytes)
{
	const bool bHasBegun = M_Payload.Num() >= FRTSNetMoveBatch::HeaderBytes;
	if (not bHasBegun || EntryBytes == nullptr || NumEntryBytes < FRTSNetMoveBatch::MinEntryBytes)
	{
		return false;
	}
	if (M_NumEntries >= FRTSNetMoveBatch::MaxEntries || NumEntryBytes > GetBytesLeft())
	{
		return false;
	}
	M_Payload.Append(EntryBytes, NumEntryBytes);
	++M_NumEntries;
	M_Payload[RTSNetMoveBatchPrivate::CountOffset] = static_cast<uint8>(M_NumEntries);
	return true;
}

bool FRTSNetMoveBatchWriter::TryAppendRosterGeneration(const uint8 WireGeneration)
{
	if (M_Payload.Num() != FRTSNetMoveBatch::HeaderBytes || M_NumEntries != 0)
	{
		return false;
	}
	M_Payload.Add(WireGeneration);
	return true;
}

bool FRTSNetMoveBatchReader::TryRead(const uint8* Payload, const int32 NumPayloadBytes,
                                     FRTSNetBatchHeader& OutHeader, const uint8*& OutEntryBytes,
                                     int32& OutNumEntryBytes)
{
	using namespace RTSNetMoveBatchPrivate;
	OutEntryBytes = nullptr;
	OutNumEntryBytes = 0;
	if (Payload == nullptr || NumPayloadBytes < FRTSNetMoveBatch::HeaderBytes
		|| NumPayloadBytes > FRTSNetMoveBatch::MaxBatchBytes)
	{
		return false;
	}
	const int32 EntryCount = Payload[CountOffset];
	const int32 NumEntryBytes = NumPayloadBytes - FRTSNetMoveBatch::HeaderBytes;
	const bool bIsHeartbeatWithBytes = EntryCount == 0 && NumEntryBytes != 0;
	if (bIsHeartbeatWithBytes || NumEntryBytes < EntryCount * FRTSNetMoveBatch::MinEntryBytes)
	{
		return false;
	}
	OutHeader.ClockEpoch = Payload[EpochOffset];
	OutHeader.HostStampMs = ReadLittleEndian(Payload + StampOffset, StampBytes);
	OutHeader.BatchNumber = static_cast<uint16>(ReadLittleEndian(Payload + NumberOffset, NumberBytes));
	OutHeader.EntryCount = static_cast<uint8>(EntryCount);
	OutHeader.EntryKind = Payload[KindOffset];
	if (EntryCount > 0)
	{
		OutEntryBytes = Payload + FRTSNetMoveBatch::HeaderBytes;
		OutNumEntryBytes = NumEntryBytes;
	}
	return true;
}
