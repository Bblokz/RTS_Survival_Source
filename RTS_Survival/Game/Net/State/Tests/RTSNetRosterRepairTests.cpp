// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for what keeps a soldier's movement in step with the squad roster when something went out of order:
// a soldier that left the sender and came back while the client kept its timeline (the epoch is carried over),
// a client and a host that count the roster messages differently (the resync rule asks, the reset record carries
// the host's count), a batch that overtakes its roster message (kept and read when the message arrives), and the
// small rules of a batch that is too short, has bytes behind its last entry or names several unknown squads.
#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSoldierTable.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Game/Net/State/RTSNetHeldSoldierBatches.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"
#include "RTS_Survival/Game/Net/State/RTSNetRosterResync.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadRoster.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RTSNetRosterRepairTestsPrivate
{
	constexpr uint32 StampMs = 5000;
	constexpr double StampSeconds = 5.0;
	constexpr double RoundTripSeconds = 0.05;
	// Where the soldier of the tests stands when a batch must be told from another.
	constexpr double FirstX = 100.0;
	constexpr double SecondX = 700.0;
	const TCHAR* const RiflemanPath = TEXT("/Game/Units/Rifleman.Rifleman_C");

	FRTSNetSquadSlotId MakeSlotId(const uint32 SquadId, const uint8 Slot)
	{
		FRTSNetSquadSlotId SlotId;
		SlotId.SquadId = SquadId;
		SlotId.Slot = Slot;
		return SlotId;
	}

	/** Appends one entry: a soldier that stands at X. */
	bool AppendStanding(TArray<uint8>& InOutBytes, const FRTSNetSquadSlotId SlotId, const double X, const uint16 Sequence,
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
		InOutBytes.Append(EntryBytes, FMath::Max(NumEntryBytes, 0));
		return NumEntryBytes > 0;
	}

	/** What a soldier batch holds behind its header: the byte of its roster generation, then one standing soldier. */
	TArray<uint8> MakeBatch(const uint32 Generation, const FRTSNetSquadSlotId SlotId, const double X, const uint16 Sequence,
	                        const FRTSWirePositionGrid& Grid)
	{
		TArray<uint8> Bytes;
		Bytes.Add(FRTSNetRosterGeneration::ToWire(Generation));
		AppendStanding(Bytes, SlotId, X, Sequence, Grid);
		return Bytes;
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

	/** Keeps every entry of every batch a sender's pass sends, with the batch it went out in. */
	struct FEntrySink final : IRTSNetMoveBatchSink
	{
		struct FSentEntry
		{
			TArray<uint8> Bytes;
			uint32 StampMs = 0;
			uint16 BatchNumber = 0;
		};

		virtual void BeginMoveBatch(const uint32 HostStampMs) override
		{
			M_OpenStampMs = HostStampMs;
			M_OpenEntries.Reset();
		}

		virtual bool TryAppendMoveEntry(const uint8* EntryBytes, const int32 NumEntryBytes) override
		{
			M_OpenEntries.AddDefaulted_GetRef().Append(EntryBytes, NumEntryBytes);
			return true;
		}

		virtual bool TrySendMoveBatch(uint16& OutBatchNumber) override
		{
			OutBatchNumber = ++LastBatchNumber;
			for (const TArray<uint8>& EntryBytes : M_OpenEntries)
			{
				FSentEntry& Entry = Entries.AddDefaulted_GetRef();
				Entry.Bytes = EntryBytes;
				Entry.StampMs = M_OpenStampMs;
				Entry.BatchNumber = OutBatchNumber;
			}
			return true;
		}

		TArray<FSentEntry> Entries;
		uint16 LastBatchNumber = 0;

	private:
		TArray<TArray<uint8>> M_OpenEntries;
		uint32 M_OpenStampMs = 0;
	};

	/** One soldier in a sender, and the entries the sender sends for it. */
	struct FSoldierSendBench
	{
		FRTSNetMoveSender Sender;
		FEntrySink Sink;
		FRTSWirePositionGrid Grid;
		FRTSNetUnitId UnitId = MakeSlotId(1, 0).ToUnitId();
		double NowSeconds = 1.0;

		FSoldierSendBench()
		{
			FRTSNetWireSetup().MakeGrid(Grid);
			Sender.SetWireGrid(Grid);
		}

		/** Sends the soldier as standing at X in a pass one second after the last. */
		void SendStandingAt(const double X)
		{
			FRTSUnitMoveState Standing;
			Standing.Position = FVector(X, 200.0, 40.0);
			Standing.TimeSeconds = NowSeconds;
			Sender.BeginFrame();
			Sender.SetUnitState(UnitId, Standing);
			Sender.RunPass(NowSeconds, Sink);
			NowSeconds += 1.0;
		}

		/** @return What the timeline made of the last entry sent; RejectedInvalid when it cannot be read. */
		ERTSPredictionApplyResult ApplyLastEntry(FRTSMoveTimeline& Timeline, uint8* OutEpoch = nullptr) const
		{
			if (Sink.Entries.IsEmpty())
			{
				return ERTSPredictionApplyResult::RejectedInvalid;
			}
			const FEntrySink::FSentEntry& Entry = Sink.Entries.Last();
			FRTSNetUnitId ReadUnitId;
			FRTSMovePrediction Prediction;
			int32 NumBytesRead = 0;
			if (not FRTSNetMoveEntry::TryRead(Entry.Bytes.GetData(), Entry.Bytes.Num(), Grid, Entry.StampMs, ReadUnitId,
			                                  Prediction, NumBytesRead))
			{
				return ERTSPredictionApplyResult::RejectedInvalid;
			}
			if (OutEpoch != nullptr)
			{
				*OutEpoch = Prediction.Epoch;
			}
			return Timeline.ApplyPrediction(Prediction, Prediction.Keyframes[0].TimeSeconds);
		}
	};

	/** A host roster with one squad of one soldier, and a client that takes the messages the test hands it. */
	struct FRosterBench
	{
		FRTSNetHostRoster Host;
		FRTSNetClientSquads Client;
		FRTSWirePositionGrid Grid;
		TArray<uint8> Message;
		uint32 SquadId = 0;
		uint8 Slot = 0;
		double HostSeconds = 0.0;

		FRosterBench()
		{
			const FRTSNetWireSetup Setup;
			Setup.MakeGrid(Grid);
			Client.SetWireSetup(Setup);
			FRTSNetRosterSquadKey Key;
			Key.NetId = 77;
			SquadId = Host.AddSquad(Key, 1, HostSeconds);
			Host.TryAddSoldier(SquadId, RiflemanPath, HostSeconds, Slot);
		}

		FRTSNetSquadSlotId GetSlotId() const { return MakeSlotId(SquadId, Slot); }

		/** @return Whether the host had a message to build; it is in Message then, and counted by the host. */
		bool Build()
		{
			HostSeconds += 1.0;
			return Host.BuildMessage(Message, HostSeconds);
		}

		bool Deliver() { return Client.ReadRosterMessage(Message.GetData(), Message.Num()); }

		/** Builds and delivers every message the host owes. @return How many. */
		int32 BuildAndDeliverAll()
		{
			int32 NumMessages = 0;
			while (Build())
			{
				Deliver();
				++NumMessages;
			}
			return NumMessages;
		}

		/** A batch built under the host's generation of now, with the soldier at X. */
		bool ReadBatch(const double X, const uint16 Sequence)
		{
			const TArray<uint8> Batch = MakeBatch(Host.GetGeneration(), GetSlotId(), X, Sequence, Grid);
			return Client.ReadMoveBatch(Batch.GetData(), Batch.Num(), 1, StampMs);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEpochCarriedOverTest, "RTS.Net.State.MoveSender.EpochCarriedOver",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEpochCarriedOverTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	// A soldier goes out of sight and comes back before a roster message told the client: the client keeps the
	// soldier's timeline, the host makes a new record for it.
	FSoldierSendBench Bench;
	FRTSMoveTimeline KeptTimeline;
	FRTSMoveTimeline ControlTimeline;
	Bench.Sender.AddUnit(Bench.UnitId, RoundTripSeconds);
	Bench.SendStandingAt(FirstX);
	TestEqual(TEXT("the first stay sends the soldier"), Bench.Sink.Entries.Num(), 1);
	TestTrue(TEXT("and the client takes it"), Bench.ApplyLastEntry(KeptTimeline) == ERTSPredictionApplyResult::Applied
	         && Bench.ApplyLastEntry(ControlTimeline) == ERTSPredictionApplyResult::Applied);
	TestEqual(TEXT("a unit that is not held has no epoch to follow"), Bench.Sender.GetEpochAfter(MakeSlotId(9, 0).ToUnitId()),
	          static_cast<uint8>(0));
	const uint8 NextEpoch = Bench.Sender.GetEpochAfter(Bench.UnitId);
	TestEqual(TEXT("the stay after the first is epoch 1"), NextEpoch, static_cast<uint8>(1));
	Bench.Sender.RemoveUnit(Bench.UnitId);

	// What a record that starts at zero again does: the client takes its first prediction for one it has.
	Bench.Sender.AddUnit(Bench.UnitId, RoundTripSeconds);
	Bench.SendStandingAt(SecondX);
	TestEqual(TEXT("the record without the epoch sends the soldier"), Bench.Sink.Entries.Num(), 2);
	TestTrue(TEXT("and the client ignores it as old"),
	         Bench.ApplyLastEntry(ControlTimeline) == ERTSPredictionApplyResult::IgnoredStale);
	Bench.Sender.RemoveUnit(Bench.UnitId);

	// With the epoch carried over the same prediction is of a new stay.
	Bench.Sender.AddUnit(Bench.UnitId, RoundTripSeconds, NextEpoch);
	Bench.SendStandingAt(SecondX);
	TestEqual(TEXT("the record with the epoch sends the soldier"), Bench.Sink.Entries.Num(), 3);
	uint8 SentEpoch = 0;
	TestTrue(TEXT("and the client takes it"), Bench.ApplyLastEntry(KeptTimeline, &SentEpoch) == ERTSPredictionApplyResult::Applied);
	TestEqual(TEXT("under the epoch that was carried over"), SentEpoch, NextEpoch);
	TestEqual(TEXT("which is the stay the client is in from now on"), KeptTimeline.GetLastEpoch(), NextEpoch);

	// The epoch is one byte: the stay after 255 is 0, and the client takes that for newer too.
	constexpr uint8 LastEpoch = 255;
	Bench.Sender.RemoveUnit(Bench.UnitId);
	Bench.Sender.AddUnit(Bench.UnitId, RoundTripSeconds, LastEpoch);
	FRTSMoveTimeline WrapTimeline;
	Bench.SendStandingAt(FirstX);
	TestTrue(TEXT("epoch 255 is taken"), Bench.ApplyLastEntry(WrapTimeline) == ERTSPredictionApplyResult::Applied);
	TestEqual(TEXT("the epoch after 255 is 0"), Bench.Sender.GetEpochAfter(Bench.UnitId), static_cast<uint8>(0));
	Bench.Sender.RemoveUnit(Bench.UnitId);
	Bench.Sender.AddUnit(Bench.UnitId, RoundTripSeconds, 0);
	Bench.SendStandingAt(SecondX);
	TestTrue(TEXT("and epoch 0 after 255 is taken"), Bench.ApplyLastEntry(WrapTimeline) == ERTSPredictionApplyResult::Applied);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetResetTwiceThenAckTest, "RTS.Net.State.MoveSender.ResetTwiceThenAck",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetResetTwiceThenAckTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	FSoldierSendBench Bench;
	FRTSMoveTimeline Timeline;
	Bench.Sender.AddUnit(Bench.UnitId, RoundTripSeconds);
	Bench.SendStandingAt(FirstX);
	TestTrue(TEXT("the first stay is taken"), Bench.ApplyLastEntry(Timeline) == ERTSPredictionApplyResult::Applied);
	const uint16 FirstStayBatch = Bench.Sink.LastBatchNumber;

	// Two resets with nothing sent between them: the next prediction is two stays on.
	Bench.Sender.ResetUnit(Bench.UnitId);
	Bench.Sender.ResetUnit(Bench.UnitId);
	Bench.SendStandingAt(SecondX);
	TestEqual(TEXT("the reset record sends the soldier again"), Bench.Sink.Entries.Num(), 2);
	uint8 SentEpoch = 0;
	TestTrue(TEXT("the client takes it"), Bench.ApplyLastEntry(Timeline, &SentEpoch) == ERTSPredictionApplyResult::Applied);
	TestEqual(TEXT("as epoch 2"), SentEpoch, static_cast<uint8>(2));
	const FRTSMoveSendRecord* Record = Bench.Sender.FindRecord(Bench.UnitId);
	TestTrue(TEXT("the record waits for its acknowledgement"), Record != nullptr && Record->bHasUnackedPrediction);

	// The acknowledgement of the batch from before the resets arrives late: it is not for this record.
	FRTSNetAckedBatches Acked;
	Acked.BatchNumbers[0] = FirstStayBatch;
	Acked.Num = 1;
	Bench.Sender.NoteBatchesAcked(Acked, Bench.NowSeconds);
	TestEqual(TEXT("an acknowledgement from before the resets counts for no entry"), Bench.Sender.GetStats().EntriesAcked, 0ll);
	TestEqual(TEXT("it is of an earlier stay"), Bench.Sender.GetStats().EntriesAckedForEarlierStay, 1ll);
	Record = Bench.Sender.FindRecord(Bench.UnitId);
	TestTrue(TEXT("and the record still waits"), Record != nullptr && Record->bHasUnackedPrediction);
	Acked.BatchNumbers[0] = Bench.Sink.LastBatchNumber;
	Bench.Sender.NoteBatchesAcked(Acked, Bench.NowSeconds);
	TestEqual(TEXT("the acknowledgement of its own batch counts"), Bench.Sender.GetStats().EntriesAcked, 1ll);
	Record = Bench.Sender.FindRecord(Bench.UnitId);
	TestTrue(TEXT("and the record waits no longer"), Record != nullptr && not Record->bHasUnackedPrediction);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetAheadOfRosterRuleTest, "RTS.Net.State.Roster.ResyncAheadOfRoster",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetAheadOfRosterRuleTest::RunTest(const FString& Parameters)
{
	constexpr double StartSeconds = 100.0;
	constexpr double StepSeconds = 0.5;
	// Batches ahead of the roster, two a second: asked for once that lasted AheadOfRosterSeconds.
	FRTSNetRosterResyncRule::FClientState State;
	double NowSeconds = StartSeconds;
	for (; NowSeconds < StartSeconds + FRTSNetRosterResyncRule::AheadOfRosterSeconds; NowSeconds += StepSeconds)
	{
		FRTSNetRosterResyncRule::NoteAheadOfRoster(State, NowSeconds);
		TestFalse(TEXT("a short stretch ahead of the roster asks for nothing"),
		          FRTSNetRosterResyncRule::TryTakeRequest(State, NowSeconds));
	}
	FRTSNetRosterResyncRule::NoteAheadOfRoster(State, NowSeconds);
	TestTrue(TEXT("a stretch of the whole wait asks for the roster"), FRTSNetRosterResyncRule::TryTakeRequest(State, NowSeconds));
	FRTSNetRosterResyncRule::NoteReset(State);
	TestFalse(TEXT("the reset record ends the stretch"), State.bWantsRoster || State.bIsAhead);

	// One batch in step between them: the roster message was only late, however long batches were ahead.
	FRTSNetRosterResyncRule::FClientState LateMessages;
	for (NowSeconds = StartSeconds; NowSeconds < StartSeconds + 3.0 * FRTSNetRosterResyncRule::AheadOfRosterSeconds;
	     NowSeconds += StepSeconds)
	{
		FRTSNetRosterResyncRule::NoteAheadOfRoster(LateMessages, NowSeconds);
		FRTSNetRosterResyncRule::NoteAheadOfRoster(LateMessages, NowSeconds + 0.5 * StepSeconds);
		FRTSNetRosterResyncRule::NoteInStepWithRoster(LateMessages);
	}
	TestFalse(TEXT("batches in step between batches ahead ask for nothing"), LateMessages.bWantsRoster);

	// Two stretches with a pause between them are not one.
	FRTSNetRosterResyncRule::FClientState Paused;
	FRTSNetRosterResyncRule::NoteAheadOfRoster(Paused, StartSeconds);
	FRTSNetRosterResyncRule::NoteAheadOfRoster(Paused, StartSeconds + FRTSNetRosterResyncRule::AheadOfRosterSeconds
	                                           + FRTSNetRosterResyncRule::AheadOfRosterGapSeconds);
	TestFalse(TEXT("a batch after a pause starts a new stretch"), Paused.bWantsRoster);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHeldSoldierBatchesTest, "RTS.Net.State.Roster.HeldBatches",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHeldSoldierBatchesTest::RunTest(const FString& Parameters)
{
	constexpr double StartSeconds = 50.0;
	constexpr int32 NumBytes = 20;
	constexpr uint32 FirstStampMs = 1000;
	uint8 Bytes[FRTSNetMoveBatch::MaxBatchBytes + 1] = {};
	FRTSNetHeldSoldierBatches Held;
	TestFalse(TEXT("no bytes are no batch"), Held.Hold(nullptr, NumBytes, 1, 0, StartSeconds));
	TestFalse(TEXT("nor is an empty batch"), Held.Hold(Bytes, 0, 1, 0, StartSeconds));
	TestFalse(TEXT("nor one larger than a batch may be"),
	          Held.Hold(Bytes, FRTSNetMoveBatch::MaxBatchBytes + 1, 1, 0, StartSeconds));
	TestTrue(TEXT("nothing of that is kept"), Held.Num() == 0 && Held.GetStats().Refused == 3);

	// More than fit: the newest stay, in the order they arrived. The first byte tells them apart.
	constexpr int32 NumTooMany = 3;
	for (int32 Index = 0; Index < FRTSNetHeldSoldierBatches::MaxBatches + NumTooMany; ++Index)
	{
		Bytes[0] = static_cast<uint8>(Index);
		TestTrue(TEXT("a batch is kept"), Held.Hold(Bytes, NumBytes, Index + 1, FirstStampMs + Index, StartSeconds));
	}
	TestEqual(TEXT("no more than fit are kept"), Held.Num(), FRTSNetHeldSoldierBatches::MaxBatches);
	TestEqual(TEXT("the oldest left"), Held.GetStats().PushedOut, static_cast<int64>(NumTooMany));
	TestTrue(TEXT("the first kept is the oldest that stayed"), Held.Get(0).EntryBytes[0] == NumTooMany
	         && Held.Get(0).NumEntries == NumTooMany + 1 && Held.Get(0).StampMs == FirstStampMs + NumTooMany
	         && Held.Get(0).NumEntryBytes == NumBytes);
	TestEqual(TEXT("the last kept is the newest"), static_cast<int32>(Held.Get(Held.Num() - 1).EntryBytes[0]),
	          FRTSNetHeldSoldierBatches::MaxBatches + NumTooMany - 1);
	Held.RemoveAt(0);
	TestEqual(TEXT("a batch that was read leaves"), static_cast<int32>(Held.Get(0).EntryBytes[0]), NumTooMany + 1);

	// Kept for HoldSeconds and no longer; a batch that arrives later stays for its own time.
	const double LaterSeconds = StartSeconds + 0.75 * FRTSNetHeldSoldierBatches::HoldSeconds;
	Held.Hold(Bytes, NumBytes, 1, 0, LaterSeconds);
	Held.Expire(StartSeconds + FRTSNetHeldSoldierBatches::HoldSeconds);
	TestEqual(TEXT("nothing leaves before its time"), Held.GetStats().Expired, 0ll);
	Held.Expire(StartSeconds + 1.5 * FRTSNetHeldSoldierBatches::HoldSeconds);
	TestTrue(TEXT("the old ones left, the late one stayed"), Held.Num() == 1 && Held.Get(0).HeldAtSeconds == LaterSeconds);
	Held.Reset();
	TestEqual(TEXT("a reset drops the rest"), Held.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetBatchAheadOfRosterHeldTest, "RTS.Net.State.Roster.BatchAheadIsHeld",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetBatchAheadOfRosterHeldTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	constexpr double StartSeconds = 10.0;
	// The soldier goes out of sight (message 2) and comes back (message 3); its batch of generation 3 overtakes
	// both messages.
	FRosterBench Bench;
	Bench.Client.SetLocalSeconds(StartSeconds);
	TestEqual(TEXT("the first message reaches the client"), Bench.BuildAndDeliverAll(), 1);
	Bench.Host.SetSoldierHidden(Bench.SquadId, Bench.Slot, true);
	Bench.Build();
	const TArray<uint8> HiddenMessage = Bench.Message;
	Bench.Host.SetSoldierHidden(Bench.SquadId, Bench.Slot, false);
	Bench.Build();
	const TArray<uint8> ShownMessage = Bench.Message;
	TestFalse(TEXT("a batch ahead of the roster is not acknowledged"), Bench.ReadBatch(SecondX, 0));
	TestTrue(TEXT("it is kept"), Bench.Client.GetHeldBatches().Num() == 1
	         && Bench.Client.GetTable().GetStats().BatchesAheadOfRoster == 1 && Bench.Client.GetTable().GetStats().EntriesRead == 0);
	Bench.Client.ReadRosterMessage(HiddenMessage.GetData(), HiddenMessage.Num());
	TestTrue(TEXT("and still kept after a message that is not the one it waits for"),
	         Bench.Client.GetHeldBatches().Num() == 1 && Bench.Client.GetStats().HeldBatchesRead == 0);
	Bench.Client.ReadRosterMessage(ShownMessage.GetData(), ShownMessage.Num());
	TestTrue(TEXT("its message reads it"), Bench.Client.GetHeldBatches().Num() == 0 && Bench.Client.GetStats().HeldBatchesRead == 1);
	TestTrue(TEXT("the soldier stands where the host has it, without a resend"),
	         GetHasKeyframeAt(Bench.Client.GetTable(), Bench.GetSlotId(), SecondX));
	TestTrue(TEXT("the host's resend is acknowledged"), Bench.ReadBatch(SecondX, 1));

	// A batch that waited for the message that hides its soldier: read, and passed over as any batch for a
	// hidden soldier.
	FRosterBench HiddenBench;
	HiddenBench.Client.SetLocalSeconds(StartSeconds);
	HiddenBench.BuildAndDeliverAll();
	HiddenBench.Host.SetSoldierHidden(HiddenBench.SquadId, HiddenBench.Slot, true);
	HiddenBench.Build();
	TestFalse(TEXT("the batch ahead of the hiding message is kept"), HiddenBench.ReadBatch(SecondX, 0));
	HiddenBench.Deliver();
	TestTrue(TEXT("the message reads it"), HiddenBench.Client.GetStats().HeldBatchesRead == 1);
	TestTrue(TEXT("and the hidden soldier takes nothing of it"),
	         not GetHasKeyframeAt(HiddenBench.Client.GetTable(), HiddenBench.GetSlotId(), SecondX)
	         && HiddenBench.Client.GetTable().GetStats().EntriesOfEarlierRoster == 1);

	// A batch whose message takes longer than the hold: dropped, the host's resend brings the soldier.
	FRosterBench LateBench;
	LateBench.Client.SetLocalSeconds(StartSeconds);
	LateBench.BuildAndDeliverAll();
	uint8 SecondSlot = 0;
	LateBench.Host.TryAddSoldier(LateBench.SquadId, RiflemanPath, LateBench.HostSeconds, SecondSlot);
	LateBench.Build();
	TestFalse(TEXT("the batch ahead is kept"), LateBench.ReadBatch(SecondX, 0));
	LateBench.Client.SetLocalSeconds(StartSeconds + 1.5 * FRTSNetHeldSoldierBatches::HoldSeconds);
	LateBench.Deliver();
	TestTrue(TEXT("a message that comes too late reads nothing"), LateBench.Client.GetStats().HeldBatchesRead == 0
	         && LateBench.Client.GetHeldBatches().GetStats().Expired == 1
	         && not GetHasKeyframeAt(LateBench.Client.GetTable(), LateBench.GetSlotId(), SecondX));
	TestTrue(TEXT("the host's resend is read and acknowledged"), LateBench.ReadBatch(SecondX, 1)
	         && GetHasKeyframeAt(LateBench.Client.GetTable(), LateBench.GetSlotId(), SecondX));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHeldBatchGenerationWrapTest, "RTS.Net.State.Roster.HeldBatchGenerationWrap",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHeldBatchGenerationWrapTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	// The generation byte of a batch wraps from 255 to 0: a batch of generation 256 is ahead of a client at 255.
	constexpr uint32 LastGenerationOfTheByte = 255;
	FRosterBench Bench;
	Bench.BuildAndDeliverAll();
	bool bIsHidden = false;
	while (Bench.Host.GetGeneration() < LastGenerationOfTheByte)
	{
		bIsHidden = not bIsHidden;
		Bench.Host.SetSoldierHidden(Bench.SquadId, Bench.Slot, bIsHidden);
		Bench.BuildAndDeliverAll();
	}
	TestTrue(TEXT("both sides are at generation 255, the soldier in sight"), not bIsHidden
	         && Bench.Host.GetGeneration() == LastGenerationOfTheByte
	         && Bench.Client.GetRosterGeneration() == LastGenerationOfTheByte);
	uint8 SecondSlot = 0;
	Bench.Host.TryAddSoldier(Bench.SquadId, RiflemanPath, Bench.HostSeconds, SecondSlot);
	Bench.Build();
	TestEqual(TEXT("the byte of generation 256 is 0"), FRTSNetRosterGeneration::ToWire(Bench.Host.GetGeneration()),
	          static_cast<uint8>(0));
	TestFalse(TEXT("the batch of generation 256 is ahead of the roster"), Bench.ReadBatch(SecondX, 0));
	TestEqual(TEXT("and kept"), Bench.Client.GetHeldBatches().Num(), 1);
	Bench.Deliver();
	TestTrue(TEXT("message 256 reads it"), Bench.Client.GetStats().HeldBatchesRead == 1
	         && GetHasKeyframeAt(Bench.Client.GetTable(), Bench.GetSlotId(), SecondX));
	TestTrue(TEXT("and the next batch is in step"), Bench.ReadBatch(SecondX, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetGenerationMismatchRepairTest, "RTS.Net.State.Roster.GenerationMismatchRepair",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetGenerationMismatchRepairTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	constexpr double StartSeconds = 10.0;
	constexpr double StepSeconds = 0.5;
	FRosterBench Bench;
	Bench.Client.SetLocalSeconds(StartSeconds);
	Bench.BuildAndDeliverAll();
	// The host counts a message the client never counts: from here on every batch is ahead of the roster.
	Bench.Host.SetSoldierHidden(Bench.SquadId, Bench.Slot, true);
	Bench.Build();
	Bench.Host.SetSoldierHidden(Bench.SquadId, Bench.Slot, false);
	Bench.Build();
	Bench.Deliver();
	TestTrue(TEXT("the client is one message behind the host"),
	         Bench.Client.GetRosterGeneration() + 1 == Bench.Host.GetGeneration());

	uint16 Sequence = 0;
	double NowSeconds = StartSeconds;
	for (; NowSeconds < StartSeconds + FRTSNetRosterResyncRule::AheadOfRosterSeconds; NowSeconds += StepSeconds)
	{
		Bench.Client.SetLocalSeconds(NowSeconds);
		TestFalse(TEXT("no batch is acknowledged while the counts differ"), Bench.ReadBatch(SecondX, Sequence++));
		TestFalse(TEXT("and the client does not ask at once"), Bench.Client.TryTakeRosterRequest(NowSeconds));
	}
	Bench.Client.SetLocalSeconds(NowSeconds);
	TestFalse(TEXT("still none is acknowledged"), Bench.ReadBatch(SecondX, Sequence++));
	TestFalse(TEXT("the soldier has no keyframe"), GetHasKeyframeAt(Bench.Client.GetTable(), Bench.GetSlotId(), SecondX));
	TestTrue(TEXT("batches ahead for the whole wait: the client asks for the roster"),
	         Bench.Client.TryTakeRosterRequest(NowSeconds));
	TestTrue(TEXT("what it kept meanwhile stays within its bounds"),
	         Bench.Client.GetHeldBatches().Num() <= FRTSNetHeldSoldierBatches::MaxBatches
	         && Bench.Client.GetHeldBatches().GetStats().Expired > 0);

	// The host answers with the whole roster behind a reset record, which carries the host's count.
	Bench.Host.RequestFullResend();
	TestTrue(TEXT("the host sends the roster again"), Bench.BuildAndDeliverAll() >= 1);
	TestEqual(TEXT("the client counts as the host does"), Bench.Client.GetRosterGeneration(), Bench.Host.GetGeneration());
	TestTrue(TEXT("the reset dropped what was kept"), Bench.Client.GetStats().RosterResets == 1
	         && Bench.Client.GetHeldBatches().Num() == 0);
	TestTrue(TEXT("the next batch is read and acknowledged"), Bench.ReadBatch(SecondX, Sequence++));
	TestTrue(TEXT("the soldier stands where the host has it"),
	         GetHasKeyframeAt(Bench.Client.GetTable(), Bench.GetSlotId(), SecondX));
	TestFalse(TEXT("and the client asks no more"),
	          Bench.Client.TryTakeRosterRequest(NowSeconds + 2.0 * FRTSNetRosterResyncRule::MinRequestIntervalSeconds));
	// The messages after the reset are counted alike again.
	Bench.Host.SetSoldierHidden(Bench.SquadId, Bench.Slot, true);
	Bench.BuildAndDeliverAll();
	TestEqual(TEXT("a later message keeps the counts alike"), Bench.Client.GetRosterGeneration(), Bench.Host.GetGeneration());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSoldierBatchSmallRulesTest, "RTS.Net.State.Roster.BatchSmallRules",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSoldierBatchSmallRulesTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	// A batch that ends with its generation byte, or holds no bytes: counted, not acknowledged.
	FRosterBench Bench;
	Bench.BuildAndDeliverAll();
	const uint8 OnlyGeneration[] = {FRTSNetRosterGeneration::ToWire(Bench.Host.GetGeneration())};
	TestFalse(TEXT("a batch of the generation byte alone is not acknowledged"),
	          Bench.Client.ReadMoveBatch(OnlyGeneration, UE_ARRAY_COUNT(OnlyGeneration), 1, StampMs));
	TestFalse(TEXT("nor one without bytes"), Bench.Client.ReadMoveBatch(nullptr, 0, 1, StampMs));
	TestEqual(TEXT("both are counted"), Bench.Client.GetStats().MoveBatchesTooShort, 2ll);
	TestEqual(TEXT("and neither is kept"), Bench.Client.GetHeldBatches().Num(), 0);

	// Bytes behind the last entry the header counts: the entry is taken, the batch is not acknowledged.
	const FRTSNetSquadSlotId HeldSlot = MakeSlotId(1, 0);
	FRTSNetClientSoldierTable Table;
	Table.AddSoldier(HeldSlot, 0);
	TArray<uint8> TwoEntries;
	AppendStanding(TwoEntries, HeldSlot, FirstX, 0, Bench.Grid);
	const int32 NumBytesOfOne = TwoEntries.Num();
	AppendStanding(TwoEntries, HeldSlot, SecondX, 1, Bench.Grid);
	TestTrue(TEXT("a batch that ends with its last entry is acknowledged"),
	         Table.ReadMoveBatch(TwoEntries.GetData(), NumBytesOfOne, 1, Bench.Grid, StampMs, false, 0.0));
	TestFalse(TEXT("a batch with an entry more than its header counts is not"),
	          Table.ReadMoveBatch(TwoEntries.GetData(), TwoEntries.Num(), 1, Bench.Grid, StampMs, false, 0.0));
	TestTrue(TEXT("it is counted as such, and not as read"), Table.GetStats().BatchesWithTrailingBytes == 1
	         && Table.GetStats().BatchesRead == 1 && Table.GetStats().BatchesUnreadable == 0);
	TestTrue(TEXT("the entry the header did not count was not taken"), GetHasKeyframeAt(Table, HeldSlot, FirstX));
	TArray<uint8> OneByteMore;
	AppendStanding(OneByteMore, HeldSlot, FirstX, 2, Bench.Grid);
	OneByteMore.Add(0);
	TestFalse(TEXT("nor is a batch with one byte behind its entry"),
	          Table.ReadMoveBatch(OneByteMore.GetData(), OneByteMore.Num(), 1, Bench.Grid, StampMs, false, 0.0));
	TestEqual(TEXT("counted too"), Table.GetStats().BatchesWithTrailingBytes, 2ll);

	// Every squad a batch names without the client holding the slot is reported, each once.
	TArray<uint8> ManySquads;
	AppendStanding(ManySquads, MakeSlotId(5, 0), FirstX, 0, Bench.Grid);
	AppendStanding(ManySquads, HeldSlot, SecondX, 3, Bench.Grid);
	AppendStanding(ManySquads, MakeSlotId(6, 2), FirstX, 0, Bench.Grid);
	AppendStanding(ManySquads, MakeSlotId(5, 1), FirstX, 0, Bench.Grid);
	TestFalse(TEXT("a batch with unknown slots is not acknowledged"),
	          Table.ReadMoveBatch(ManySquads.GetData(), ManySquads.Num(), 4, Bench.Grid, StampMs, false, 0.0));
	const TConstArrayView<uint32> Unknown = Table.GetUnknownSquadIdsOfLastBatch();
	TestTrue(TEXT("both unknown squads are reported, each once"), Unknown.Num() == 2 && Unknown[0] == 5 && Unknown[1] == 6);
	// Sequence 0, then 2, then this one: three predictions were newer than what the soldier had.
	TestEqual(TEXT("the entry for the held slot was taken"), Table.GetStats().PredictionsApplied, 3ll);
	TArray<uint8> TooManySquads;
	constexpr int32 NumUnknownSquads = FRTSNetClientSoldierTable::MaxUnknownSquadsOfBatch + 2;
	constexpr uint32 FirstUnknownSquadId = 20;
	for (int32 Index = 0; Index < NumUnknownSquads; ++Index)
	{
		AppendStanding(TooManySquads, MakeSlotId(FirstUnknownSquadId + Index, 0), FirstX, 0, Bench.Grid);
	}
	Table.ReadMoveBatch(TooManySquads.GetData(), TooManySquads.Num(), NumUnknownSquads, Bench.Grid, StampMs, false, 0.0);
	TestEqual(TEXT("no more squads are reported than the list holds"), Table.GetUnknownSquadIdsOfLastBatch().Num(),
	          FRTSNetClientSoldierTable::MaxUnknownSquadsOfBatch);
	Table.ReadMoveBatch(TwoEntries.GetData(), NumBytesOfOne, 1, Bench.Grid, StampMs, false, 0.0);
	TestEqual(TEXT("a batch without unknown slots reports none"), Table.GetUnknownSquadIdsOfLastBatch().Num(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
