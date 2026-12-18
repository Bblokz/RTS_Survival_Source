// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"

namespace RTSNetMoveSenderTestsPrivate
{
	constexpr uint64 FirstUnitId = 1000;
	// One keyframe (99 bits) behind a two-byte id, and how many of those a batch of 900 bytes holds after its
	// header of 9 (Tools/Multiplayer/move_entry_model.py).
	constexpr int32 StandingEntryBytes = 15;
	constexpr int32 StandingEntriesPerBatch = 59;
	// 200 standing units: three full batches and one with the rest.
	constexpr int32 FullBatchesOf200 = 3;
	constexpr int32 LastBatchEntriesOf200 = 200 - FullBatchesOf200 * StandingEntriesPerBatch;
	static_assert(LastBatchEntriesOf200 == 23, "The tests below count on this split");
	constexpr double FrameSeconds = 0.016;

	inline FRTSNetUnitId MakeId(const uint64 Value)
	{
		FRTSNetUnitId UnitId;
		UnitId.Value = Value;
		return UnitId;
	}

	struct FSentEntryRead
	{
		FRTSNetUnitId UnitId;
		FRTSMovePrediction Prediction;
		int32 BatchIndex = 0;
	};

	/** Takes the batches of a pass through the real batch writer; the test says how many sends it allows. */
	struct FRecordingSink : IRTSNetMoveBatchSink
	{
		FRTSNetMoveBatchWriter Writer;
		TArray<TArray<uint8>> SentPayloads;
		TArray<uint16> SentNumbers;
		uint16 NextBatchNumber = 0;
		// Sends still allowed; negative for no limit.
		int32 NumSendsAllowed = -1;
		int32 NumRefused = 0;

		virtual void BeginMoveBatch(const uint32 HostStampMs) override
		{
			Writer.Begin(0, HostStampMs, NextBatchNumber, ERTSNetBatchEntryKind::MovePrediction);
		}

		virtual bool TryAppendMoveEntry(const uint8* EntryBytes, const int32 NumEntryBytes) override
		{
			return Writer.TryAppendEntry(EntryBytes, NumEntryBytes);
		}

		virtual bool TrySendMoveBatch(uint16& OutBatchNumber) override
		{
			if (NumSendsAllowed == 0)
			{
				++NumRefused;
				return false;
			}
			NumSendsAllowed -= NumSendsAllowed > 0 ? 1 : 0;
			SentPayloads.Add(Writer.GetPayload());
			SentNumbers.Add(NextBatchNumber);
			OutBatchNumber = NextBatchNumber;
			++NextBatchNumber;
			return true;
		}

		/** @return Every entry of every batch sent from FirstBatchIndex on, read as a client reads them. */
		TArray<FSentEntryRead> ReadEntries(FAutomationTestBase& Test, const FRTSWirePositionGrid& Grid,
		                                   const int32 FirstBatchIndex = 0) const
		{
			TArray<FSentEntryRead> Entries;
			for (int32 BatchIndex = FirstBatchIndex; BatchIndex < SentPayloads.Num(); ++BatchIndex)
			{
				const TArray<uint8>& Payload = SentPayloads[BatchIndex];
				FRTSNetBatchHeader Header;
				const uint8* EntryBytes = nullptr;
				int32 NumEntryBytes = 0;
				if (Payload.Num() > FRTSNetMoveBatch::MaxBatchBytes
					|| not FRTSNetMoveBatchReader::TryRead(Payload.GetData(), Payload.Num(), Header, EntryBytes, NumEntryBytes))
				{
					Test.AddError(FString::Printf(TEXT("batch %d of %d bytes cannot be read"), BatchIndex, Payload.Num()));
					continue;
				}
				int32 Offset = 0;
				for (int32 EntryIndex = 0; EntryIndex < Header.EntryCount; ++EntryIndex)
				{
					FSentEntryRead Entry;
					Entry.BatchIndex = BatchIndex;
					int32 NumBytesRead = 0;
					if (not FRTSNetMoveEntry::TryRead(EntryBytes + Offset, NumEntryBytes - Offset, Grid, Header.HostStampMs,
					                                  Entry.UnitId, Entry.Prediction, NumBytesRead))
					{
						Test.AddError(FString::Printf(TEXT("entry %d of batch %d cannot be read"), EntryIndex, BatchIndex));
						break;
					}
					Offset += NumBytesRead;
					Entries.Add(Entry);
				}
				if (Offset != NumEntryBytes)
				{
					Test.AddError(FString::Printf(TEXT("batch %d has %d bytes after its entries"), BatchIndex,
					                              NumEntryBytes - Offset));
				}
			}
			return Entries;
		}
	};

	/** A sender with units in a row along Y, 500 cm apart, that the test moves and passes over. */
	struct FSenderBench
	{
		FRTSNetMoveSender Sender;
		FRecordingSink Sink;
		FRTSWirePositionGrid Grid;
		TArray<FRTSUnitMoveState> States;
		double NowSeconds = 10.0;

		explicit FSenderBench(const int32 NumUnits)
		{
			const FRTSNetWireSetup Setup;
			Setup.MakeGrid(Grid);
			Sender.SetWireGrid(Grid);
			for (int32 Index = 0; Index < NumUnits; ++Index)
			{
				Sender.AddUnit(MakeId(FirstUnitId + Index), 0.0);
				FRTSUnitMoveState& State = States.AddDefaulted_GetRef();
				State.Position = FVector(0.0, 500.0 * Index, 100.0);
				State.YawDegrees = 90.f;
			}
		}

		/** @param NumSendsAllowed Batches the transport takes in this pass; negative for all. */
		void RunPass(const int32 NumSendsAllowed = -1)
		{
			Sink.NumSendsAllowed = NumSendsAllowed;
			Sender.BeginFrame();
			for (int32 Index = 0; Index < States.Num(); ++Index)
			{
				States[Index].TimeSeconds = NowSeconds;
				Sender.SetUnitState(MakeId(FirstUnitId + Index), States[Index]);
			}
			Sender.RunPass(NowSeconds, Sink);
		}

		const FRTSMoveSendRecord& GetRecord(const int32 Index) const
		{
			return *Sender.FindRecord(MakeId(FirstUnitId + Index));
		}
	};

	inline FRTSNetAckedBatches MakeAcked(const TArray<int32>& BatchNumbers)
	{
		FRTSNetAckedBatches Acked;
		for (const int32 BatchNumber : BatchNumbers)
		{
			Acked.BatchNumbers[Acked.Num++] = static_cast<uint16>(BatchNumber);
		}
		return Acked;
	}
}
