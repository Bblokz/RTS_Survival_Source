// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the host's move pass (FRTSNetMoveSender, FRTSNetWallTimeRule): how entries fill batches of at most 900
// bytes, that a unit's record only counts a prediction as sent when its batch was taken by the transport, that
// the units of a refused batch come first in the next pass, that an acknowledged batch reaches the record of
// every unit in it (and one that fell out of the remembered batches reaches none), and that a paused host sends
// its moving units to a standstill.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include <limits>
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

	FRTSNetUnitId MakeId(const uint64 Value)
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

	FRTSNetAckedBatches MakeAcked(const TArray<int32>& BatchNumbers)
	{
		FRTSNetAckedBatches Acked;
		for (const int32 BatchNumber : BatchNumbers)
		{
			Acked.BatchNumbers[Acked.Num++] = static_cast<uint16>(BatchNumber);
		}
		return Acked;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveSenderBatchFillingTest, "RTS.Net.State.MoveSender.BatchFilling",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveSenderBatchFillingTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveSenderTestsPrivate;
	constexpr int32 NumUnits = 200;
	FSenderBench Bench(NumUnits);
	Bench.RunPass();

	// 200 entries of 15 bytes: three batches of 59 (894 bytes) and one of 23 (354 bytes).
	TestEqual(TEXT("batches for 200 standing units"), Bench.Sink.SentPayloads.Num(), FullBatchesOf200 + 1);
	for (int32 BatchIndex = 0; BatchIndex < Bench.Sink.SentPayloads.Num(); ++BatchIndex)
	{
		const int32 ExpectedEntries = BatchIndex < FullBatchesOf200 ? StandingEntriesPerBatch : LastBatchEntriesOf200;
		const int32 ExpectedBytes = FRTSNetMoveBatch::HeaderBytes + ExpectedEntries * StandingEntryBytes;
		TestEqual(*FString::Printf(TEXT("bytes of batch %d"), BatchIndex), Bench.Sink.SentPayloads[BatchIndex].Num(),
		          ExpectedBytes);
		TestTrue(*FString::Printf(TEXT("batch %d fits one packet"), BatchIndex),
		         Bench.Sink.SentPayloads[BatchIndex].Num() <= FRTSNetMoveBatch::MaxBatchBytes);
	}
	const TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(*this, Bench.Grid);
	TestEqual(TEXT("entries read back"), Entries.Num(), NumUnits);
	for (int32 Index = 0; Index < Entries.Num() && Index < NumUnits; ++Index)
	{
		const FSentEntryRead& Entry = Entries[Index];
		const bool bIsTheUnit = Entry.UnitId.Value == FirstUnitId + Index && Entry.Prediction.NumKeyframes == 1
			&& Entry.Prediction.Keyframes[0].Position == Bench.States[Index].Position
			&& Entry.Prediction.Keyframes[0].TimeSeconds == 10.0 && Entry.Prediction.Keyframes[0].YawDegrees == 90.f;
		if (not bIsTheUnit || Entry.BatchIndex != Index / StandingEntriesPerBatch)
		{
			AddError(FString::Printf(TEXT("entry %d is unit %llu in batch %d with %d keyframes"), Index,
			                         Entry.UnitId.Value, Entry.BatchIndex, Entry.Prediction.NumKeyframes));
		}
	}
	const FRTSNetMoveSendStats& Stats = Bench.Sender.GetStats();
	TestTrue(TEXT("stats of the first pass"),
	         Stats.EntriesSent == 200 && Stats.EntryBytesSent == 3000 && Stats.BatchesSent == 4 && Stats.Resends == 0
	         && Stats.PassesCutShort == 0 && Stats.EntriesNotSent == 0 && Stats.UnitsLeftInLastPass == 0);
	TestTrue(TEXT("every entry of the first pass is a first prediction of one keyframe"),
	         Stats.SentFirst == 200 && Stats.KeyframesSent == 200 && Stats.SentPosition == 0 && Stats.SentYaw == 0
	         && Stats.SentStopped == 0 && Stats.SentRunningOut == 0 && Stats.SentTeleport == 0
	         && Stats.EntriesNotWritable == 0);

	// Units that did not change owe nothing until their wait for a report is over.
	Bench.NowSeconds += FrameSeconds;
	Bench.RunPass();
	TestEqual(TEXT("nothing goes out for unchanged units a frame later"), Bench.Sink.SentPayloads.Num(), 4);

	// No report came for 0.3 s: every unit's state goes out again.
	Bench.NowSeconds = 10.3;
	Bench.RunPass();
	TestEqual(TEXT("batches after the resend"), Bench.Sink.SentPayloads.Num(), 8);
	TestEqual(TEXT("resends"), static_cast<int32>(Bench.Sender.GetStats().Resends), NumUnits);
	TestTrue(TEXT("a resend for a standing unit counts as a standing resend"),
	         Bench.Sender.GetStats().SentResendStanding == NumUnits && Bench.Sender.GetStats().SentResendMoving == 0);

	// Both rounds are reported: nothing is owed, and nothing goes out later.
	Bench.Sender.NoteBatchesAcked(MakeAcked({7, 6, 5, 4, 3, 2, 1, 0}), 10.35);
	int32 NumUnacked = 0;
	for (int32 Index = 0; Index < NumUnits; ++Index)
	{
		NumUnacked += Bench.GetRecord(Index).bHasUnackedPrediction ? 1 : 0;
	}
	TestEqual(TEXT("units still waiting for a report"), NumUnacked, 0);
	TestEqual(TEXT("reports that reached a record"), static_cast<int32>(Bench.Sender.GetStats().EntriesAcked), 400);
	Bench.NowSeconds = 11.0;
	Bench.RunPass();
	Bench.NowSeconds = 12.0;
	Bench.RunPass();
	TestEqual(TEXT("nothing goes out for reported standing units"), Bench.Sink.SentPayloads.Num(), 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveSenderCommitMeansSentTest, "RTS.Net.State.MoveSender.CommitMeansSent",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveSenderCommitMeansSentTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveSenderTestsPrivate;
	constexpr int32 NumUnits = 200;
	FSenderBench Bench(NumUnits);
	// The transport takes one batch and refuses the second.
	Bench.RunPass(1);
	TestEqual(TEXT("batches taken"), Bench.Sink.SentPayloads.Num(), 1);
	TestEqual(TEXT("batches refused"), Bench.Sink.NumRefused, 1);
	for (int32 Index = 0; Index < NumUnits; ++Index)
	{
		const FRTSMoveSendRecord& Record = Bench.GetRecord(Index);
		const bool bWasInTakenBatch = Index < StandingEntriesPerBatch;
		const bool bCountsAsSent = Record.bHasSentPrediction && Record.bHasUnackedPrediction && Record.NextSequence == 1
			&& not Record.LastSent.GetIsEmpty();
		const bool bIsUntouched = not Record.bHasSentPrediction && not Record.bHasUnackedPrediction
			&& Record.NextSequence == 0 && Record.LastSent.GetIsEmpty() && not Record.bHasObservedYaw;
		if (bWasInTakenBatch ? not bCountsAsSent : not bIsUntouched)
		{
			AddError(FString::Printf(TEXT("unit %d: record does not match what was sent"), Index));
		}
	}
	const FRTSNetMoveSendStats& Stats = Bench.Sender.GetStats();
	TestTrue(TEXT("stats after the refused batch"),
	         Stats.EntriesSent == 59 && Stats.BatchesSent == 1 && Stats.PassesCutShort == 1 && Stats.EntriesNotSent == 59
	         && Stats.UnitsLeftInLastPass == 141);
	TestTrue(TEXT("the next pass starts with the first unit of the refused batch"),
	         Bench.Sender.GetNextPassStartUnit().Value == FirstUnitId + 59);

	// One batch per pass: every unit goes out exactly once, in the order of the row, each with sequence zero.
	for (int32 Pass = 1; Pass < 4; ++Pass)
	{
		Bench.NowSeconds += FrameSeconds;
		Bench.RunPass(1);
		const uint64 ExpectedStart = FirstUnitId + FMath::Min((Pass + 1) * StandingEntriesPerBatch, 177);
		if (Bench.Sender.GetNextPassStartUnit().Value != ExpectedStart)
		{
			AddError(FString::Printf(TEXT("after pass %d the next pass starts with unit %llu, expected %llu"), Pass,
			                         Bench.Sender.GetNextPassStartUnit().Value, ExpectedStart));
		}
	}
	TestEqual(TEXT("batches after four passes"), Bench.Sink.SentPayloads.Num(), 4);
	// The last batch held the last 23 units and nothing was left to refuse.
	TestEqual(TEXT("batches refused in four passes"), Bench.Sink.NumRefused, 3);
	const TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(*this, Bench.Grid);
	TestEqual(TEXT("entries after four passes"), Entries.Num(), NumUnits);
	for (int32 Index = 0; Index < Entries.Num() && Index < NumUnits; ++Index)
	{
		if (Entries[Index].UnitId.Value != FirstUnitId + Index || Entries[Index].Prediction.Sequence != 0)
		{
			AddError(FString::Printf(TEXT("entry %d is unit %llu with sequence %d"), Index, Entries[Index].UnitId.Value,
			                         static_cast<int32>(Entries[Index].Prediction.Sequence)));
		}
	}
	TestEqual(TEXT("units left by the last pass"), Bench.Sender.GetStats().UnitsLeftInLastPass, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveSenderFairnessTest, "RTS.Net.State.MoveSender.Fairness",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveSenderFairnessTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveSenderTestsPrivate;
	constexpr int32 NumUnits = 200;
	constexpr int32 NumPasses = 20;
	FSenderBench Bench(NumUnits);
	TArray<int32> SendsPerUnit;
	SendsPerUnit.SetNumZeroed(NumUnits);
	// Every unit needs a prediction in every pass (it stands a metre from where it stood), and the transport
	// takes one batch per pass: 59 of 200 units.
	for (int32 Pass = 0; Pass < NumPasses; ++Pass)
	{
		for (FRTSUnitMoveState& State : Bench.States)
		{
			State.Position.X += 100.0;
		}
		Bench.RunPass(1);
		Bench.NowSeconds += FrameSeconds;
		const uint64 ExpectedFirst = FirstUnitId + (Pass * StandingEntriesPerBatch) % NumUnits;
		const TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(*this, Bench.Grid, Pass);
		if (Entries.Num() != StandingEntriesPerBatch || Entries[0].UnitId.Value != ExpectedFirst)
		{
			AddError(FString::Printf(TEXT("pass %d sent %d entries starting with unit %llu, expected 59 from %llu"),
			                         Pass, Entries.Num(), Entries.Num() > 0 ? Entries[0].UnitId.Value : 0, ExpectedFirst));
			continue;
		}
		for (const FSentEntryRead& Entry : Entries)
		{
			++SendsPerUnit[static_cast<int32>(Entry.UnitId.Value - FirstUnitId)];
		}
	}
	// 1180 sends over 200 units: five or six each. Without the moving start the first 59 would have had 20.
	int32 Fewest = MAX_int32;
	int32 Most = 0;
	for (const int32 Sends : SendsPerUnit)
	{
		Fewest = FMath::Min(Fewest, Sends);
		Most = FMath::Max(Most, Sends);
	}
	TestEqual(TEXT("fewest sends of a unit"), Fewest, 5);
	TestEqual(TEXT("most sends of a unit"), Most, 6);
	TestEqual(TEXT("passes cut short"), static_cast<int32>(Bench.Sender.GetStats().PassesCutShort), NumPasses);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveSenderAckMappingTest, "RTS.Net.State.MoveSender.AckMapping",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveSenderAckMappingTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveSenderTestsPrivate;
	{
		FSenderBench Bench(3);
		// Batch numbers the sender did not use: heartbeats of the channel.
		Bench.Sink.NextBatchNumber = 40;
		Bench.RunPass();
		TestTrue(TEXT("three units go out in one batch"),
		         Bench.Sink.SentPayloads.Num() == 1 && Bench.Sink.SentNumbers[0] == 40);
		Bench.Sender.NoteBatchesAcked(MakeAcked({39, 41, 296}), 10.02);
		TestTrue(TEXT("the report of another batch reaches no record"),
		         Bench.GetRecord(0).bHasUnackedPrediction && Bench.Sender.GetStats().EntriesAcked == 0);
		Bench.Sender.NoteBatchesAcked(MakeAcked({40}), 10.05);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const FRTSMoveSendRecord& Record = Bench.GetRecord(Index);
			if (Record.bHasUnackedPrediction || not FMath::IsNearlyEqual(Record.RoundTripSeconds, 0.05, 1.0e-6))
			{
				AddError(FString::Printf(TEXT("unit %d: unacked %d, round trip %f, expected reported after 0.05 s"), Index,
				                         Record.bHasUnackedPrediction ? 1 : 0, Record.RoundTripSeconds));
			}
		}
		Bench.Sender.NoteBatchesAcked(MakeAcked({40}), 10.9);
		TestTrue(TEXT("a batch is reported once"),
		         Bench.Sender.GetStats().EntriesAcked == 3
		         && FMath::IsNearlyEqual(Bench.GetRecord(0).RoundTripSeconds, 0.05, 1.0e-6));
	}
	{
		// A unit that was removed while its batch was under way, and the row that took its place.
		FSenderBench Bench(3);
		Bench.RunPass();
		TestTrue(TEXT("a held unit is removed"), Bench.Sender.RemoveUnit(MakeId(FirstUnitId)));
		TestFalse(TEXT("a unit is removed once"), Bench.Sender.RemoveUnit(MakeId(FirstUnitId)));
		TestTrue(TEXT("the other units are still held"),
		         Bench.Sender.GetNumUnits() == 2 && not Bench.Sender.GetHasUnit(MakeId(FirstUnitId))
		         && Bench.Sender.FindRecord(MakeId(FirstUnitId + 1)) != nullptr
		         && Bench.Sender.FindRecord(MakeId(FirstUnitId + 2)) != nullptr);
		Bench.Sender.NoteBatchesAcked(MakeAcked({0}), 10.05);
		TestTrue(TEXT("the report reaches the units that are left"),
		         not Bench.GetRecord(1).bHasUnackedPrediction && not Bench.GetRecord(2).bHasUnackedPrediction
		         && Bench.Sender.GetStats().EntriesAcked == 2 && Bench.Sender.GetStats().EntriesAckedForGoneUnit == 1);
		TestFalse(TEXT("an id is held once"), Bench.Sender.AddUnit(MakeId(FirstUnitId + 1), 0.0));
		TestFalse(TEXT("zero is no unit"), Bench.Sender.AddUnit(MakeId(0), 0.0));
		TestFalse(TEXT("one is no unit"), Bench.Sender.AddUnit(MakeId(1), 0.0));
	}
	{
		// More batches than are remembered: unit 0 goes out in batch 0, then unit 1 alone in batches 1 to 256,
		// which takes the place of batch 0.
		FSenderBench Bench(2);
		Bench.RunPass();
		for (int32 Pass = 0; Pass < FRTSNetMoveSender::NumRememberedBatches; ++Pass)
		{
			Bench.NowSeconds += 0.0005;
			Bench.States[1].Position.X += 100.0;
			Bench.RunPass();
		}
		TestEqual(TEXT("batches sent"), Bench.Sink.SentPayloads.Num(), FRTSNetMoveSender::NumRememberedBatches + 1);
		Bench.Sender.NoteBatchesAcked(MakeAcked({0}), Bench.NowSeconds);
		TestTrue(TEXT("a batch that is no longer remembered reaches no record"),
		         Bench.GetRecord(0).bHasUnackedPrediction && Bench.GetRecord(1).bHasUnackedPrediction
		         && Bench.Sender.GetStats().EntriesAcked == 0);
		Bench.Sender.NoteBatchesAcked(MakeAcked({256}), Bench.NowSeconds);
		TestTrue(TEXT("the batch that took its place reaches its own unit"),
		         Bench.GetRecord(0).bHasUnackedPrediction && not Bench.GetRecord(1).bHasUnackedPrediction
		         && Bench.Sender.GetStats().EntriesAcked == 1);
		// The unit of the forgotten batch is sent again once its wait is over.
		Bench.NowSeconds = 10.4;
		Bench.RunPass();
		const TArray<FSentEntryRead> Resent = Bench.Sink.ReadEntries(*this, Bench.Grid, FRTSNetMoveSender::NumRememberedBatches + 1);
		TestTrue(TEXT("the unit whose report was lost is sent again"),
		         Resent.Num() == 1 && Resent[0].UnitId.Value == FirstUnitId && Bench.Sender.GetStats().Resends == 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveSenderResendOnTimeTest, "RTS.Net.State.MoveSender.ResendOnTime",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveSenderResendOnTimeTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveSenderTestsPrivate;
	// A unit stops; the keyframe that says so is lost. Its wait for a report is 0.25 s.
	FSenderBench Bench(1);
	Bench.RunPass();
	TestEqual(TEXT("the standing keyframe goes out"), Bench.Sink.SentPayloads.Num(), 1);
	// It settles a few centimetres on, within the tolerance: looked at, nothing owed yet.
	Bench.NowSeconds = 10.2;
	Bench.States[0].Position.X += 5.0;
	Bench.RunPass();
	Bench.NowSeconds = 10.234;
	Bench.RunPass();
	TestEqual(TEXT("nothing goes out before the wait is over"), Bench.Sink.SentPayloads.Num(), 1);
	// The first pass after the wait sends again, not the first pass a quarter of a second after the last look.
	Bench.NowSeconds = 10.26;
	Bench.RunPass();
	TestTrue(TEXT("the resend goes out in the pass the wait is over"),
	         Bench.Sink.SentPayloads.Num() == 2 && Bench.Sender.GetStats().Resends == 1);

	// Still no report: the wait doubles per resend (0.5, 1, 2 s) and stays at 2 s.
	struct FResendStep
	{
		double TooEarlySeconds;
		double DueSeconds;
	};
	const FResendStep Steps[] = {{10.70, 10.77}, {11.70, 11.78}, {13.70, 13.79}, {15.70, 15.80}};
	int32 ExpectedBatches = 2;
	for (const FResendStep& Step : Steps)
	{
		Bench.NowSeconds = Step.TooEarlySeconds;
		Bench.RunPass();
		TestEqual(*FString::Printf(TEXT("no resend yet at %.2f"), Step.TooEarlySeconds), Bench.Sink.SentPayloads.Num(),
		          ExpectedBatches);
		Bench.NowSeconds = Step.DueSeconds;
		Bench.RunPass();
		++ExpectedBatches;
		TestEqual(*FString::Printf(TEXT("resend at %.2f"), Step.DueSeconds), Bench.Sink.SentPayloads.Num(),
		          ExpectedBatches);
	}
	const TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(*this, Bench.Grid, 5);
	TestTrue(TEXT("a resend says where the unit is now, at the time of its batch"),
	         Entries.Num() == 1 && Entries[0].Prediction.NumKeyframes == 1
	         && Entries[0].Prediction.Keyframes[0].TimeSeconds == 15.8
	         && FVector::Dist(Entries[0].Prediction.Keyframes[0].Position, Bench.States[0].Position) <= 3.0);
	Bench.Sender.NoteBatchesAcked(MakeAcked({5}), 15.85);
	Bench.NowSeconds = 20.0;
	Bench.RunPass();
	TestEqual(TEXT("a reported unit is not sent again"), Bench.Sink.SentPayloads.Num(), 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveSenderPauseTest, "RTS.Net.State.MoveSender.Pause",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveSenderPauseTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveSenderTestsPrivate;
	TestEqual(TEXT("a paused match has no speed"), FRTSNetWallTimeRule::GetWallSpeedScale(true, 1.0), 0.0);
	TestEqual(TEXT("a match at half speed"), FRTSNetWallTimeRule::GetWallSpeedScale(false, 0.5), 0.5);
	TestEqual(TEXT("a match at full speed"), FRTSNetWallTimeRule::GetWallSpeedScale(false, 1.0), 1.0);
	TestEqual(TEXT("a negative dilation"), FRTSNetWallTimeRule::GetWallSpeedScale(false, -2.0), 0.0);
	TestEqual(TEXT("a dilation that is no number"),
	          FRTSNetWallTimeRule::GetWallSpeedScale(false, std::numeric_limits<double>::quiet_NaN()), 0.0);

	FRTSUnitMoveState Scaled;
	Scaled.Velocity = FVector(500.0, -100.0, 0.0);
	Scaled.bHasYawRate = true;
	Scaled.YawRateDegreesPerSecond = 30.f;
	Scaled.MaxTurnRateDegreesPerSecond = 40.f;
	FRTSNetWallTimeRule::Apply(Scaled, 0.5);
	TestTrue(TEXT("half speed halves every rate"),
	         Scaled.Velocity == FVector(250.0, -50.0, 0.0) && Scaled.YawRateDegreesPerSecond == 15.f
	         && Scaled.MaxTurnRateDegreesPerSecond == 20.f && Scaled.bHasYawRate);
	FRTSUnitMoveState Paused;
	Paused.Velocity = FVector(500.0, 0.0, 0.0);
	FRTSNetWallTimeRule::Apply(Paused, 0.0);
	TestTrue(TEXT("a paused unit neither moves nor turns"),
	         Paused.Velocity.IsZero() && Paused.bHasYawRate && Paused.YawRateDegreesPerSecond == 0.f);

	// A unit that drives at 5 m/s when the host pauses.
	constexpr double SpeedCmPerSecond = 500.0;
	FSenderBench Bench(1);
	FRTSUnitMoveState& State = Bench.States[0];
	State.YawDegrees = 0.f;
	State.Velocity = FVector(SpeedCmPerSecond, 0.0, 0.0);
	Bench.RunPass();
	TArray<FSentEntryRead> Entries = Bench.Sink.ReadEntries(*this, Bench.Grid);
	if (Entries.Num() != 1 || Entries[0].Prediction.NumKeyframes < 2)
	{
		AddError(TEXT("a driving unit did not get a prediction of two keyframes or more"));
		return true;
	}
	const FRTSMovePrediction Driving = Entries[0].Prediction;
	const double DrivingSeconds = Driving.GetEndTime() - Driving.Keyframes[0].TimeSeconds;
	const double DrivingCm = Driving.Keyframes[Driving.NumKeyframes - 1].Position.X - Driving.Keyframes[0].Position.X;
	TestTrue(TEXT("the prediction reaches seconds ahead at the unit's speed"),
	         DrivingSeconds > 1.0 && FMath::Abs(DrivingCm - SpeedCmPerSecond * DrivingSeconds) <= 4.0);
	Bench.Sender.NoteBatchesAcked(MakeAcked({0}), 10.05);

	// Half a second on the unit is where the prediction said: nothing goes out.
	Bench.NowSeconds = 10.5;
	State.Position.X += SpeedCmPerSecond * 0.5;
	Bench.RunPass();
	TestEqual(TEXT("a unit on its prediction costs nothing"), Bench.Sink.SentPayloads.Num(), 1);

	// The host pauses: the unit stays where it is and reports the speed it had. The rule makes that zero.
	const FVector PausedPosition = State.Position;
	Bench.NowSeconds += FrameSeconds;
	FRTSNetWallTimeRule::Apply(State, FRTSNetWallTimeRule::GetWallSpeedScale(true, 1.0));
	Bench.RunPass();
	Entries = Bench.Sink.ReadEntries(*this, Bench.Grid, 1);
	const bool bWasStopped = Entries.Num() == 1 && Entries[0].Prediction.NumKeyframes == 1
		&& FVector::Dist(Entries[0].Prediction.Keyframes[0].Position, PausedPosition) <= 3.0;
	TestTrue(TEXT("the first paused frame sends the unit to a standstill"), bWasStopped);
	Bench.Sender.NoteBatchesAcked(MakeAcked({1}), Bench.NowSeconds + 0.05);
	for (const double PausedTime : {10.6, 11.0, 12.0, 14.0})
	{
		Bench.NowSeconds = PausedTime;
		Bench.RunPass();
	}
	TestEqual(TEXT("a paused host sends nothing more"), Bench.Sink.SentPayloads.Num(), 2);
	const FRTSMoveSample DrawnInPause = Bench.GetRecord(0).LastSent.Evaluate(14.0);
	TestTrue(TEXT("the client draws the unit where it was paused"),
	         DrawnInPause.bIsValid && FVector::Dist(DrawnInPause.Position, PausedPosition) <= 3.0);

	// The match goes on: the unit drives again from where it stood.
	Bench.NowSeconds = 15.0;
	State.Velocity = FVector(SpeedCmPerSecond, 0.0, 0.0);
	State.bHasYawRate = false;
	Bench.RunPass();
	Entries = Bench.Sink.ReadEntries(*this, Bench.Grid, 2);
	TestTrue(TEXT("the unit gets a prediction when the match goes on"),
	         Entries.Num() == 1 && Entries[0].Prediction.NumKeyframes >= 2
	         && FVector::Dist(Entries[0].Prediction.Keyframes[0].Position, PausedPosition) <= 3.0);

	// At half speed a prediction covers half the ground per second of the stamps.
	FSenderBench SlowBench(1);
	FRTSUnitMoveState& SlowState = SlowBench.States[0];
	SlowState.YawDegrees = 0.f;
	SlowState.Velocity = FVector(SpeedCmPerSecond, 0.0, 0.0);
	FRTSNetWallTimeRule::Apply(SlowState, FRTSNetWallTimeRule::GetWallSpeedScale(false, 0.5));
	SlowBench.RunPass();
	Entries = SlowBench.Sink.ReadEntries(*this, SlowBench.Grid);
	if (Entries.Num() != 1 || Entries[0].Prediction.NumKeyframes < 2)
	{
		AddError(TEXT("a unit at half speed did not get a prediction of two keyframes or more"));
		return true;
	}
	const FRTSMovePrediction Slow = Entries[0].Prediction;
	const double SlowSeconds = Slow.GetEndTime() - Slow.Keyframes[0].TimeSeconds;
	const double SlowCm = Slow.Keyframes[Slow.NumKeyframes - 1].Position.X - Slow.Keyframes[0].Position.X;
	TestTrue(TEXT("half speed predicts half the ground"),
	         SlowSeconds > 1.0 && FMath::Abs(SlowCm - SpeedCmPerSecond * 0.5 * SlowSeconds) <= 4.0);
	return true;
}

#endif
