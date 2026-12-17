// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the state batch (FRTSNetMoveBatchWriter / FRTSNetMoveBatchReader): the bytes of the header, entries
// there and back, the 900 byte limit and that a payload that cannot be a batch is refused whole.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"

namespace RTSNetMoveBatchTestsPrivate
{
	/** @return Whether the reader takes the payload; the out values are those of the reader. */
	bool TryReadPayload(const TArray<uint8>& Payload, FRTSNetBatchHeader& OutHeader, const uint8*& OutEntryBytes,
	                    int32& OutNumEntryBytes)
	{
		return FRTSNetMoveBatchReader::TryRead(Payload.GetData(), Payload.Num(), OutHeader, OutEntryBytes,
		                                       OutNumEntryBytes);
	}

	bool GetIsRefused(const TArray<uint8>& Payload)
	{
		FRTSNetBatchHeader Header;
		const uint8* EntryBytes = nullptr;
		int32 NumEntryBytes = 0;
		return not TryReadPayload(Payload, Header, EntryBytes, NumEntryBytes);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBatchHeaderKnownBytesTest, "RTS.Net.State.Batch.HeaderKnownBytes",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBatchHeaderKnownBytesTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveBatchTestsPrivate;
	// Computed by an independent Python model (scratchpad netstate_model.py): struct.pack('<BIHBB', ...). A
	// change here means a host and a client of different builds no longer understand each other.
	const uint8 Expected[] = {0x07, 0x78, 0x56, 0x34, 0x12, 0xEF, 0xBE, 0x00, 0x00};
	FRTSNetMoveBatchWriter Writer;
	TestEqual(TEXT("A writer that has not begun has no payload"), Writer.GetPayload().Num(), 0);
	Writer.Begin(0x07, 0x12345678u, 0xBEEF);
	const TArray<uint8>& Payload = Writer.GetPayload();
	TestEqual(TEXT("A heartbeat is the header alone"), Payload.Num(), FRTSNetMoveBatch::HeaderBytes);
	for (int32 Index = 0; Index < Payload.Num() && Index < static_cast<int32>(UE_ARRAY_COUNT(Expected)); ++Index)
	{
		TestEqual(*FString::Printf(TEXT("Header byte %d"), Index), static_cast<int32>(Payload[Index]),
		          static_cast<int32>(Expected[Index]));
	}

	FRTSNetBatchHeader Header;
	const uint8* EntryBytes = nullptr;
	int32 NumEntryBytes = INDEX_NONE;
	TestTrue(TEXT("The heartbeat is read"), TryReadPayload(Payload, Header, EntryBytes, NumEntryBytes));
	TestEqual(TEXT("Epoch"), static_cast<int32>(Header.ClockEpoch), 0x07);
	TestEqual(TEXT("Stamp"), Header.HostStampMs, 0x12345678u);
	TestEqual(TEXT("Batch number"), static_cast<int32>(Header.BatchNumber), 0xBEEF);
	TestEqual(TEXT("Entry count"), static_cast<int32>(Header.EntryCount), 0);
	TestEqual(TEXT("Entry kind without one given"), static_cast<int32>(Header.EntryKind),
	          static_cast<int32>(ERTSNetBatchEntryKind::MovePrediction));
	TestEqual(TEXT("A heartbeat has no entry bytes"), NumEntryBytes, 0);
	TestTrue(TEXT("A heartbeat has no entry pointer"), EntryBytes == nullptr);

	// The largest value of the first three fields and the second entry kind, with entries behind it.
	const uint8 ExpectedFull[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x02, 0x01, 0xAA, 0xBB, 0xCC};
	const uint8 FirstEntry[] = {0xAA};
	const uint8 SecondEntry[] = {0xBB, 0xCC};
	Writer.Begin(0xFF, 0xFFFFFFFFu, 0xFFFF, ERTSNetBatchEntryKind::AircraftAttitude);
	TestTrue(TEXT("First entry fits"), Writer.TryAppendEntry(FirstEntry, 1));
	TestTrue(TEXT("Second entry fits"), Writer.TryAppendEntry(SecondEntry, 2));
	TestEqual(TEXT("Payload length with entries"), Writer.GetPayload().Num(),
	          static_cast<int32>(UE_ARRAY_COUNT(ExpectedFull)));
	for (int32 Index = 0; Index < Writer.GetPayload().Num() && Index < static_cast<int32>(UE_ARRAY_COUNT(ExpectedFull)); ++Index)
	{
		TestEqual(*FString::Printf(TEXT("Full batch byte %d"), Index), static_cast<int32>(Writer.GetPayload()[Index]),
		          static_cast<int32>(ExpectedFull[Index]));
	}
	TestTrue(TEXT("The batch of the second kind is read"),
	         TryReadPayload(Writer.GetPayload(), Header, EntryBytes, NumEntryBytes));
	TestEqual(TEXT("Entry kind there and back"), static_cast<int32>(Header.EntryKind),
	          static_cast<int32>(ERTSNetBatchEntryKind::AircraftAttitude));
	TestEqual(TEXT("Entry bytes of the second kind"), NumEntryBytes, 3);

	// A kind this build does not know is not refused: the caller sees the byte and passes the batch over.
	TArray<uint8> UnknownKind = Writer.GetPayload();
	UnknownKind[8] = 0xC8;
	TestTrue(TEXT("A batch of an unknown kind is read"), TryReadPayload(UnknownKind, Header, EntryBytes, NumEntryBytes));
	TestEqual(TEXT("The unknown kind is handed on as sent"), static_cast<int32>(Header.EntryKind), 0xC8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBatchEntriesRoundTripTest, "RTS.Net.State.Batch.EntriesRoundTrip",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBatchEntriesRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveBatchTestsPrivate;
	const int32 EntryCounts[] = {0, 1, 7, FRTSNetMoveBatch::MaxEntries};
	for (const int32 EntryCount : EntryCounts)
	{
		FRTSNetMoveBatchWriter Writer;
		Writer.Begin(3, static_cast<uint32>(1000 + EntryCount), static_cast<uint16>(40000 + EntryCount));
		// Entry N is N % 3 + 1 bytes long and holds values that depend on N and the byte's place.
		TArray<uint8> ExpectedEntryBytes;
		for (int32 EntryIndex = 0; EntryIndex < EntryCount; ++EntryIndex)
		{
			uint8 Entry[3];
			const int32 EntryLength = EntryIndex % 3 + 1;
			for (int32 ByteIndex = 0; ByteIndex < EntryLength; ++ByteIndex)
			{
				Entry[ByteIndex] = static_cast<uint8>(EntryIndex * 7 + ByteIndex * 31 + 1);
			}
			TestTrue(*FString::Printf(TEXT("Entry %d of %d fits"), EntryIndex, EntryCount),
			         Writer.TryAppendEntry(Entry, EntryLength));
			ExpectedEntryBytes.Append(Entry, EntryLength);
		}
		TestEqual(TEXT("The writer counts its entries"), Writer.GetNumEntries(), EntryCount);

		FRTSNetBatchHeader Header;
		const uint8* EntryBytes = nullptr;
		int32 NumEntryBytes = INDEX_NONE;
		if (not TestTrue(*FString::Printf(TEXT("A batch of %d entries is read"), EntryCount),
		                 TryReadPayload(Writer.GetPayload(), Header, EntryBytes, NumEntryBytes)))
		{
			continue;
		}
		TestEqual(TEXT("Entry count there and back"), static_cast<int32>(Header.EntryCount), EntryCount);
		TestEqual(TEXT("Stamp there and back"), static_cast<int32>(Header.HostStampMs), 1000 + EntryCount);
		TestEqual(TEXT("Number there and back"), static_cast<int32>(Header.BatchNumber), 40000 + EntryCount);
		TestEqual(TEXT("Epoch there and back"), static_cast<int32>(Header.ClockEpoch), 3);
		TestEqual(TEXT("Entry bytes there and back: length"), NumEntryBytes, ExpectedEntryBytes.Num());
		const bool bSameBytes = NumEntryBytes == ExpectedEntryBytes.Num()
			&& (NumEntryBytes == 0 || FMemory::Memcmp(EntryBytes, ExpectedEntryBytes.GetData(), NumEntryBytes) == 0);
		TestTrue(*FString::Printf(TEXT("Entry bytes there and back: content (%d entries)"), EntryCount), bSameBytes);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBatchSizeLimitTest, "RTS.Net.State.Batch.ClosesAt900Bytes",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBatchSizeLimitTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveBatchTestsPrivate;
	constexpr int32 LargeEntryBytes = 100;
	uint8 LargeEntry[LargeEntryBytes];
	FMemory::Memset(LargeEntry, 0x5A, LargeEntryBytes);

	FRTSNetMoveBatchWriter Writer;
	TestFalse(TEXT("No entry before Begin"), Writer.TryAppendEntry(LargeEntry, LargeEntryBytes));
	Writer.Begin(0, 0, 0);
	// 9 + 8 x 100 = 809 bytes; a ninth entry would make 909.
	for (int32 EntryIndex = 0; EntryIndex < 8; ++EntryIndex)
	{
		TestTrue(*FString::Printf(TEXT("Entry %d of 100 bytes fits"), EntryIndex),
		         Writer.TryAppendEntry(LargeEntry, LargeEntryBytes));
	}
	TestFalse(TEXT("The entry that would pass 900 bytes is refused"), Writer.TryAppendEntry(LargeEntry, LargeEntryBytes));
	TestEqual(TEXT("A refused entry leaves the batch as it was: bytes"), Writer.GetPayload().Num(), 809);
	TestEqual(TEXT("A refused entry leaves the batch as it was: count"), Writer.GetNumEntries(), 8);
	TestEqual(TEXT("Bytes left"), Writer.GetBytesLeft(), 91);
	TestTrue(TEXT("An entry that fills the batch to the byte fits"), Writer.TryAppendEntry(LargeEntry, 91));
	TestEqual(TEXT("The batch is exactly the limit"), Writer.GetPayload().Num(), FRTSNetMoveBatch::MaxBatchBytes);
	TestFalse(TEXT("A full batch takes not one byte more"), Writer.TryAppendEntry(LargeEntry, 1));
	TestFalse(TEXT("An empty entry is refused"), Writer.TryAppendEntry(LargeEntry, 0));
	TestFalse(TEXT("A null entry is refused"), Writer.TryAppendEntry(nullptr, 4));
	TestFalse(TEXT("The reader takes the full batch"), GetIsRefused(Writer.GetPayload()));
	TestEqual(TEXT("Count byte of the full batch"), static_cast<int32>(Writer.GetPayload()[7]), 9);

	// The entry count has 8 bits: entry 256 is refused though bytes are left.
	Writer.Begin(0, 0, 1);
	for (int32 EntryIndex = 0; EntryIndex < FRTSNetMoveBatch::MaxEntries; ++EntryIndex)
	{
		Writer.TryAppendEntry(LargeEntry, 1);
	}
	TestEqual(TEXT("255 entries fit"), Writer.GetNumEntries(), FRTSNetMoveBatch::MaxEntries);
	TestFalse(TEXT("Entry 256 is refused"), Writer.TryAppendEntry(LargeEntry, 1));
	Writer.Begin(0, 0, 2);
	TestEqual(TEXT("Begin starts an empty batch again"), Writer.GetPayload().Num(), FRTSNetMoveBatch::HeaderBytes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBatchRefusedPayloadsTest, "RTS.Net.State.Batch.RefusesBadPayloads",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBatchRefusedPayloadsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveBatchTestsPrivate;
	const uint8 FirstEntry[] = {0x11};
	const uint8 SecondEntry[] = {0x22, 0x33};
	FRTSNetMoveBatchWriter Writer;
	Writer.Begin(1, 5000, 77);
	Writer.TryAppendEntry(FirstEntry, 1);
	Writer.TryAppendEntry(SecondEntry, 2);
	const TArray<uint8> Whole = Writer.GetPayload();
	TestFalse(TEXT("The whole batch is read"), GetIsRefused(Whole));

	// Cut short at every length: without a whole header, or with fewer bytes than its two entries need at
	// least, it is refused. With 2 or 3 entry bytes it cannot be told from a whole batch.
	for (int32 Length = 0; Length < Whole.Num(); ++Length)
	{
		TArray<uint8> Truncated(Whole.GetData(), Length);
		const bool bMustBeRefused = Length < FRTSNetMoveBatch::HeaderBytes + 2;
		TestEqual(*FString::Printf(TEXT("Batch cut to %d bytes is refused"), Length), GetIsRefused(Truncated),
		          bMustBeRefused);
	}

	FRTSNetBatchHeader Header;
	const uint8* EntryBytes = nullptr;
	int32 NumEntryBytes = 0;
	TestFalse(TEXT("A null payload is refused"),
	          FRTSNetMoveBatchReader::TryRead(nullptr, FRTSNetMoveBatch::HeaderBytes, Header, EntryBytes, NumEntryBytes));

	TArray<uint8> Heartbeat;
	Heartbeat.Init(0, FRTSNetMoveBatch::HeaderBytes);
	TestFalse(TEXT("A heartbeat of zeros is read"), GetIsRefused(Heartbeat));
	Heartbeat.Add(0);
	TestTrue(TEXT("A heartbeat with a byte after its header is refused"), GetIsRefused(Heartbeat));

	TArray<uint8> Garbage;
	Garbage.Init(0xFF, FRTSNetMoveBatch::HeaderBytes);
	TestTrue(TEXT("255 entries without a byte are refused"), GetIsRefused(Garbage));
	Garbage.Init(0xFF, FRTSNetMoveBatch::HeaderBytes + 254);
	TestTrue(TEXT("255 entries in 254 bytes are refused"), GetIsRefused(Garbage));
	Garbage.Init(0xFF, FRTSNetMoveBatch::HeaderBytes + 255);
	TestFalse(TEXT("255 entries of one byte are read"), GetIsRefused(Garbage));

	TArray<uint8> TooLong;
	TooLong.Init(1, FRTSNetMoveBatch::MaxBatchBytes);
	TestFalse(TEXT("A payload of the limit is read"), GetIsRefused(TooLong));
	TooLong.Add(1);
	TestTrue(TEXT("A payload one byte over the limit is refused"), GetIsRefused(TooLong));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBatchStampAndNumberTest, "RTS.Net.State.Batch.StampAndNumberRules",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBatchStampAndNumberTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("A stamp is whole milliseconds, rounded down"), FRTSNetMoveBatch::MakeHostStampMs(12.3456), 12345u);
	TestEqual(TEXT("Time zero"), FRTSNetMoveBatch::MakeHostStampMs(0.0), 0u);
	TestEqual(TEXT("A negative time gives zero"), FRTSNetMoveBatch::MakeHostStampMs(-3.0), 0u);
	TestEqual(TEXT("A time that is not a number gives zero"),
	          FRTSNetMoveBatch::MakeHostStampMs(std::numeric_limits<double>::quiet_NaN()), 0u);
	TestEqual(TEXT("An infinite time gives zero"),
	          FRTSNetMoveBatch::MakeHostStampMs(std::numeric_limits<double>::infinity()), 0u);
	// 2^32 ms: the stamp starts again after 49.7 days.
	TestEqual(TEXT("The stamp wraps at 2^32 ms"), FRTSNetMoveBatch::MakeHostStampMs(4294967.2965), 0u);
	TestEqual(TEXT("Last stamp before the wrap"), FRTSNetMoveBatch::MakeHostStampMs(4294967.2955), 4294967295u);
	TestEqual(TEXT("Stamp back to seconds"), FRTSNetMoveBatch::GetHostSeconds(12345u), 12.345);
	// A stamp is never later than the time it was made at, and less than a millisecond earlier.
	for (int32 Step = 0; Step < 2000; ++Step)
	{
		const double HostSeconds = Step * 0.00737;
		const double Back = FRTSNetMoveBatch::GetHostSeconds(FRTSNetMoveBatch::MakeHostStampMs(HostSeconds));
		if (Back > HostSeconds + 1.e-9 || Back < HostSeconds - 0.001 - 1.e-9)
		{
			AddError(FString::Printf(TEXT("Stamp of %.6f s reads back as %.6f s"), HostSeconds, Back));
			break;
		}
	}

	TestEqual(TEXT("One ahead"), FRTSNetMoveBatch::GetBatchesAhead(11, 10), 1);
	TestEqual(TEXT("One behind"), FRTSNetMoveBatch::GetBatchesAhead(10, 11), -1);
	TestEqual(TEXT("Ahead across the wrap"), FRTSNetMoveBatch::GetBatchesAhead(2, 65534), 4);
	TestEqual(TEXT("Behind across the wrap"), FRTSNetMoveBatch::GetBatchesAhead(65534, 2), -4);
	TestEqual(TEXT("Same number"), FRTSNetMoveBatch::GetBatchesAhead(65535, 65535), 0);
	TestEqual(TEXT("Furthest ahead"), FRTSNetMoveBatch::GetBatchesAhead(32767, 0), 32767);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
