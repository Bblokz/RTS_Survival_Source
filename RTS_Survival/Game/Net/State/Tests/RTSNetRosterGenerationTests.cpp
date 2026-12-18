// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSoldierTable.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadRoster.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RTSNetRosterGenerationTestsPrivate
{
	constexpr uint32 StampMs = 5000;
	constexpr double StampSeconds = 5.0;
	const TCHAR* const RiflemanPath = TEXT("/Game/Units/Rifleman.Rifleman_C");

	FRTSNetSquadSlotId MakeSlotId(const uint32 SquadId, const uint8 Slot)
	{
		FRTSNetSquadSlotId SlotId;
		SlotId.SquadId = SquadId;
		SlotId.Slot = Slot;
		return SlotId;
	}

	/** One batch's entry bytes: a soldier that stands at X. */
	bool WriteStanding(TArray<uint8>& OutBytes, const FRTSNetSquadSlotId SlotId, const double X, const uint16 Sequence,
	                   const FRTSWirePositionGrid& Grid)
	{
		FRTSMoveKeyframe Keyframe;
		Keyframe.TimeSeconds = StampSeconds;
		Keyframe.Position = FVector(X, 200.0, 40.0);
		FRTSMovePrediction Prediction;
		Prediction.Sequence = Sequence;
		Prediction.AddKeyframe(Keyframe);
		uint8 EntryBytes[FRTSNetMoveEntry::MaxEntryBytes] = {};
		const int32 NumEntryBytes = FRTSNetMoveEntry::Write(SlotId.ToUnitId(), Prediction, Grid, StampMs, EntryBytes);
		OutBytes.Reset();
		OutBytes.Append(EntryBytes, NumEntryBytes);
		return NumEntryBytes > 0;
	}

	bool GetHasKeyframeAt(const FRTSNetClientSoldierTable& Table, const FRTSNetSquadSlotId SlotId, const double X)
	{
		const int32 Index = Table.FindIndex(SlotId);
		if (Index == INDEX_NONE)
		{
			return false;
		}
		const FRTSMoveSample Sample = Table.GetSoldier(Index).Timeline.Evaluate(StampSeconds);
		return Sample.bIsValid && Sample.Position.X == X;
	}

	/** What the client does with a "shown again" of generation Generation: as FRTSNetClientSquads::SetSoldierHidden. */
	void ShowAgain(FRTSNetClientSoldierTable& Table, const FRTSNetSquadSlotId SlotId, const uint32 Generation)
	{
		FRTSNetClientSoldier& Soldier = Table.GetSoldier(Table.FindIndex(SlotId));
		Soldier.bIsHidden = false;
		Soldier.SinceGeneration = Generation;
		Soldier.Timeline.Reset();
	}

	/** Takes every batch of a sender's pass and remembers the number of the last. */
	struct FNumberingSink final : IRTSNetMoveBatchSink
	{
		virtual void BeginMoveBatch(const uint32 HostStampMs) override
		{
		}

		virtual bool TryAppendMoveEntry(const uint8* EntryBytes, const int32 NumEntryBytes) override
		{
			return true;
		}

		virtual bool TrySendMoveBatch(uint16& OutBatchNumber) override
		{
			OutBatchNumber = ++LastBatchNumber;
			++NumBatches;
			return true;
		}

		uint16 LastBatchNumber = 0;
		int32 NumBatches = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterGenerationTest, "RTS.Net.State.Roster.Generation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterGenerationTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterGenerationTestsPrivate;
	FRTSWirePositionGrid Grid;
	TestTrue(TEXT("the default wire values give a grid"), FRTSNetWireSetup().MakeGrid(Grid));

	// The host counts the messages it builds.
	FRTSNetHostRoster Host;
	TArray<uint8> Message;
	FRTSNetRosterSquadKey Key;
	Key.NetId = 77;
	const uint32 SquadId = Host.AddSquad(Key, 1, 0.0);
	uint8 Slot = 0;
	Host.TryAddSoldier(SquadId, RiflemanPath, 0.0, Slot);
	TestEqual(TEXT("no message, generation 0"), Host.GetGeneration(), 0u);
	TestTrue(TEXT("the first message"), Host.BuildMessage(Message, 0.0));
	TestEqual(TEXT("is generation 1"), Host.GetGeneration(), 1u);
	TestFalse(TEXT("nothing owed builds nothing"), Host.BuildMessage(Message, 0.0));
	TestEqual(TEXT("and counts nothing"), Host.GetGeneration(), 1u);
	Host.SetSoldierHidden(SquadId, Slot, true);
	Host.BuildMessage(Message, 1.0);
	Host.SetSoldierHidden(SquadId, Slot, false);
	Host.BuildMessage(Message, 2.0);
	TestEqual(TEXT("hidden and shown again are two more"), Host.GetGeneration(), 3u);

	// The client: the soldier was added by message 1 and hidden by message 2. The host showed it again with
	// message 3 and built a batch for it under generation 3.
	const FRTSNetSquadSlotId SlotId = MakeSlotId(1, 0);
	TArray<uint8> Batch;
	TestTrue(TEXT("the batch is written"), WriteStanding(Batch, SlotId, 700.0, 0, Grid));

	// Order one: the roster message first.
	FRTSNetClientSoldierTable RosterFirst;
	RosterFirst.AddSoldier(SlotId, 0);
	RosterFirst.GetSoldier(0).SinceGeneration = 1;
	RosterFirst.GetSoldier(0).bIsHidden = true;
	ShowAgain(RosterFirst, SlotId, 3);
	TestTrue(TEXT("roster first: the batch is acknowledged"),
	         RosterFirst.ReadMoveBatch(Batch.GetData(), Batch.Num(), 1, Grid, StampMs, false, 0.0, 3, 3));
	TestTrue(TEXT("and its keyframe is held"), GetHasKeyframeAt(RosterFirst, SlotId, 700.0));

	// Order two: the batch overtakes the message. It is not read and not acknowledged; the message then drops
	// nothing of it, and the host's resend is taken.
	FRTSNetClientSoldierTable BatchFirst;
	BatchFirst.AddSoldier(SlotId, 0);
	BatchFirst.GetSoldier(0).SinceGeneration = 1;
	BatchFirst.GetSoldier(0).bIsHidden = true;
	TestFalse(TEXT("batch first: a batch ahead of the roster is not acknowledged"),
	          BatchFirst.ReadMoveBatch(Batch.GetData(), Batch.Num(), 1, Grid, StampMs, false, 0.0, 3, 2));
	TestTrue(TEXT("and not read"), BatchFirst.GetStats().BatchesAheadOfRoster == 1 && BatchFirst.GetStats().EntriesRead == 0);
	ShowAgain(BatchFirst, SlotId, 3);
	TestFalse(TEXT("the soldier has no keyframe after the message"), GetHasKeyframeAt(BatchFirst, SlotId, 700.0));
	TestTrue(TEXT("the resent batch is acknowledged"),
	         BatchFirst.ReadMoveBatch(Batch.GetData(), Batch.Num(), 1, Grid, StampMs, false, 0.0, 3, 3));
	TestTrue(TEXT("and the soldier stands where the host has it"), GetHasKeyframeAt(BatchFirst, SlotId, 700.0));

	// A batch from before the soldier went out of sight that arrives after it came back: passed over, and
	// acknowledged, since the host ignores that acknowledgement.
	TArray<uint8> OldBatch;
	WriteStanding(OldBatch, SlotId, 100.0, 5, Grid);
	TestTrue(TEXT("a batch of the slot's earlier use is acknowledged"),
	         BatchFirst.ReadMoveBatch(OldBatch.GetData(), OldBatch.Num(), 1, Grid, StampMs, false, 0.0, 1, 3));
	TestTrue(TEXT("but its keyframe is not taken"), GetHasKeyframeAt(BatchFirst, SlotId, 700.0)
	         && BatchFirst.GetStats().EntriesOfEarlierRoster == 1);
	// An entry for a soldier that is hidden is passed over too.
	BatchFirst.GetSoldier(0).bIsHidden = true;
	BatchFirst.GetSoldier(0).Timeline.Reset();
	TestTrue(TEXT("an entry for a hidden soldier is acknowledged"),
	         BatchFirst.ReadMoveBatch(Batch.GetData(), Batch.Num(), 1, Grid, StampMs, false, 0.0, 3, 3));
	TestFalse(TEXT("and not kept"), GetHasKeyframeAt(BatchFirst, SlotId, 700.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterGenerationFullBatchTest, "RTS.Net.State.Roster.GenerationFullBatch",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterGenerationFullBatchTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterGenerationTestsPrivate;
	FRTSWirePositionGrid Grid;
	TestTrue(TEXT("the default wire values give a grid"), FRTSNetWireSetup().MakeGrid(Grid));
	constexpr uint32 FullBatchGeneration = 300;
	// A full batch with the generation byte stays within the largest batch, and its entries are found behind it.
	TArray<uint8> Entry;
	TestTrue(TEXT("an entry is written"), WriteStanding(Entry, MakeSlotId(1, 0), 700.0, 0, Grid));
	FRTSNetMoveBatchWriter Writer;
	Writer.Begin(0, StampMs, 1, ERTSNetBatchEntryKind::SquadSlotPrediction);
	Writer.TryAppendRosterGeneration(FRTSNetRosterGeneration::ToWire(FullBatchGeneration));
	int32 NumAppended = 0;
	while (Writer.TryAppendEntry(Entry.GetData(), Entry.Num()))
	{
		++NumAppended;
	}
	const int32 NumThatFit = (FRTSNetMoveBatch::MaxBatchBytes - FRTSNetMoveBatch::HeaderBytes - 1) / Entry.Num();
	TestEqual(TEXT("a full soldier batch holds what fits behind the header and the byte"), NumAppended,
	          FMath::Min(NumThatFit, FRTSNetMoveBatch::MaxEntries));
	TestTrue(TEXT("and is no larger than a batch may be"), Writer.GetPayload().Num() <= FRTSNetMoveBatch::MaxBatchBytes);
	FRTSNetBatchHeader Header;
	const uint8* EntryBytes = nullptr;
	int32 NumEntryBytes = 0;
	TestTrue(TEXT("the reader takes it"), FRTSNetMoveBatchReader::TryRead(Writer.GetPayload().GetData(),
	                                                                   Writer.GetPayload().Num(), Header, EntryBytes,
	                                                                   NumEntryBytes));
	TestTrue(TEXT("with the byte before the first entry"), NumEntryBytes == 1 + NumAppended * Entry.Num()
	         && EntryBytes != nullptr && EntryBytes[0] == FRTSNetRosterGeneration::ToWire(FullBatchGeneration));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetAckOfEarlierStayTest, "RTS.Net.State.MoveSender.AckOfEarlierStay",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetAckOfEarlierStayTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterGenerationTestsPrivate;
	FRTSWirePositionGrid Grid;
	FRTSNetWireSetup().MakeGrid(Grid);
	FRTSNetMoveSender Sender;
	Sender.SetWireGrid(Grid);
	FNumberingSink Sink;
	const FRTSNetUnitId UnitId = MakeSlotId(1, 0).ToUnitId();
	FRTSUnitMoveState Standing;
	Standing.Position = FVector(100.0, 200.0, 40.0);
	constexpr double FirstStaySeconds = 1.0;
	constexpr double SecondStaySeconds = 2.0;

	// The soldier's first stay: its standing keyframe goes out in batch 1.
	Sender.AddUnit(UnitId, 0.05);
	Sender.BeginFrame();
	Standing.TimeSeconds = FirstStaySeconds;
	Sender.SetUnitState(UnitId, Standing);
	Sender.RunPass(FirstStaySeconds, Sink);
	TestEqual(TEXT("the first stay sends one batch"), Sink.NumBatches, 1);
	const uint16 FirstStayBatch = Sink.LastBatchNumber;

	// It goes out of sight and comes back: a new record under the same id, whose keyframe goes out in batch 2.
	Sender.RemoveUnit(UnitId);
	Sender.AddUnit(UnitId, 0.05);
	Sender.BeginFrame();
	Standing.TimeSeconds = SecondStaySeconds;
	Sender.SetUnitState(UnitId, Standing);
	Sender.RunPass(SecondStaySeconds, Sink);
	TestEqual(TEXT("the second stay sends its own batch"), Sink.NumBatches, 2);

	// The acknowledgement of batch 1 arrives late. The new record's keyframe has the sequence number the old
	// one had: it must not count as delivered.
	FRTSNetAckedBatches Acked;
	Acked.BatchNumbers[0] = FirstStayBatch;
	Acked.Num = 1;
	Sender.NoteBatchesAcked(Acked, SecondStaySeconds + 0.1);
	TestEqual(TEXT("the late acknowledgement is of the earlier stay"), Sender.GetStats().EntriesAckedForEarlierStay, 1ll);
	TestEqual(TEXT("and acknowledges nothing"), Sender.GetStats().EntriesAcked, 0ll);
	Acked.BatchNumbers[0] = Sink.LastBatchNumber;
	Sender.NoteBatchesAcked(Acked, SecondStaySeconds + 0.2);
	TestEqual(TEXT("the acknowledgement of its own batch counts"), Sender.GetStats().EntriesAcked, 1ll);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
