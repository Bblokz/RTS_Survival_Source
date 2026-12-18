// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the roster repair rules at the times the host really sends: a soldier that stands is sent again only
// every FRTSKeyframeSendRules::MaxResendWaitSeconds, and the resync rule must still come to ask. Also: entries
// passed over for a shown soldier for too long, batches kept ahead of the roster (their order, their clock),
// an entry whose unit id is no squad slot, and what a client makes of a host's wire values.
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/State/Tests/RTSNetRosterRepairTestBench.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RTSNetRosterRepairTimingTestsPrivate
{
	constexpr double StartSeconds = 10.0;
	constexpr double FrameSeconds = 1.0 / 30.0;
	// Long enough for the resend wait to reach its cap and for several capped resends after it.
	constexpr double RunSeconds = 14.0;
	// By when a rule must have asked: its own wait, and two resends of a standing soldier on top.
	constexpr double AskedBySeconds = FRTSNetRosterResyncRule::AheadOfRosterSeconds
		+ 2.0 * FRTSKeyframeSendRules::MaxResendWaitSeconds + 1.0;
	// Soldiers that walk are sent several times a second. A rule that takes a pause of this length for the end of
	// a stretch never sees a stretch of soldiers that stand.
	constexpr double PauseNoWalkingSoldierLeaves = 1.0;
	// Long after the stamp of the tests' keyframes: where a soldier is held once its last prediction ended.
	constexpr double HeldAtSeconds = RTSNetRosterRepairTestsPrivate::StampSeconds + 5.0;
	constexpr double PositionToleranceCm = 1.0;
	// After the wait of the passed-over rules.
	constexpr double LateSeconds = StartSeconds + FRTSNetRosterResyncRule::PassedOverSeconds + 0.5;
	constexpr double ThirdX = 1300.0;
	// A valid unit id whose squad part is below the first squad: a vehicle's id in a soldier batch.
	constexpr uint64 UnitIdThatIsNoSlot = 2;

	/** When a sender sent a standing soldier nobody acknowledges, pass after pass at 30 a second. */
	TArray<double> GetSendTimesOfStandingSoldier()
	{
		using namespace RTSNetRosterRepairTestsPrivate;
		TArray<double> SendTimes;
		FSoldierSendBench Bench;
		Bench.Sender.AddUnit(Bench.UnitId, RoundTripSeconds);
		for (double NowSeconds = StartSeconds; NowSeconds < StartSeconds + RunSeconds; NowSeconds += FrameSeconds)
		{
			const int32 NumBefore = Bench.Sink.Entries.Num();
			FRTSUnitMoveState Standing;
			Standing.Position = FVector(FirstX, 200.0, 40.0);
			Standing.TimeSeconds = NowSeconds;
			Bench.Sender.BeginFrame();
			Bench.Sender.SetUnitState(Bench.UnitId, Standing);
			Bench.Sender.RunPass(NowSeconds, Bench.Sink);
			if (Bench.Sink.Entries.Num() > NumBefore)
			{
				SendTimes.Add(NowSeconds);
			}
		}
		return SendTimes;
	}

	double GetLargestGap(const TArray<double>& Times)
	{
		double LargestGap = 0.0;
		for (int32 Index = 1; Index < Times.Num(); ++Index)
		{
			LargestGap = FMath::Max(LargestGap, Times[Index] - Times[Index - 1]);
		}
		return LargestGap;
	}

	/** @return Whether the soldier is held at X once its predictions ended, with that sequence as its last. */
	bool GetEndsAt(const FRTSNetClientSoldierTable& Table, const FRTSNetSquadSlotId SlotId, const double X, const uint16 Sequence)
	{
		const int32 Index = Table.FindIndex(SlotId);
		if (Index == INDEX_NONE)
		{
			return false;
		}
		const FRTSMoveTimeline& Timeline = Table.GetSoldier(Index).Timeline;
		const FRTSMoveSample Sample = Timeline.Evaluate(HeldAtSeconds);
		return Sample.bIsValid && FMath::IsNearlyEqual(Sample.Position.X, X, PositionToleranceCm)
			&& Timeline.GetLastSequence() == Sequence;
	}

	/** A bench whose soldier was hidden and shown again, both told to the client: the slot is its soldier's since generation 3. */
	void HideAndShow(RTSNetRosterRepairTestsPrivate::FRosterBench& Bench)
	{
		Bench.BuildAndDeliverAll();
		Bench.Host.SetSoldierHidden(Bench.SquadId, Bench.Slot, true);
		Bench.BuildAndDeliverAll();
		Bench.Host.SetSoldierHidden(Bench.SquadId, Bench.Slot, false);
		Bench.BuildAndDeliverAll();
	}

	/** Reads a batch built one roster message before the host's last: of the slot's earlier use. */
	bool ReadEarlierBatch(RTSNetRosterRepairTestsPrivate::FRosterBench& Bench, const double NowSeconds, const uint16 Sequence)
	{
		using namespace RTSNetRosterRepairTestsPrivate;
		Bench.Client.SetLocalSeconds(NowSeconds);
		const TArray<uint8> Batch = MakeBatch(Bench.Host.GetGeneration() - 1, Bench.GetSlotId(), SecondX, Sequence, Bench.Grid);
		return Bench.Client.ReadMoveBatch(Batch.GetData(), Batch.Num(), 1, StampMs);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetResyncAtResendTimesTest, "RTS.Net.State.Roster.ResyncAtResendTimes",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetResyncAtResendTimesTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTimingTestsPrivate;
	// One squad that stands, and a client that cannot read its batches: the batches of that one soldier are
	// all the client gets, at the times the sender sends an entry nobody acknowledges.
	const TArray<double> SendTimes = GetSendTimesOfStandingSoldier();
	const double LargestGap = GetLargestGap(SendTimes);
	TestTrue(TEXT("the soldier is sent again and again"), SendTimes.Num() >= 4);
	TestTrue(TEXT("with pauses longer than a second between two sends"), LargestGap > PauseNoWalkingSoldierLeaves);
	TestTrue(TEXT("and never longer than the longest resend wait"),
	         LargestGap <= FRTSKeyframeSendRules::MaxResendWaitSeconds + 2.0 * FrameSeconds);

	FRTSNetRosterResyncRule::FClientState Ahead;
	FRTSNetRosterResyncRule::FClientState Unknown;
	double AheadAskedAt = -1.0;
	double UnknownAskedAt = -1.0;
	for (const double SendSeconds : SendTimes)
	{
		FRTSNetRosterResyncRule::NoteAheadOfRoster(Ahead, SendSeconds);
		FRTSNetRosterResyncRule::NoteUnknownSlot(Unknown, 1, SendSeconds);
		if (AheadAskedAt < 0.0 && FRTSNetRosterResyncRule::TryTakeRequest(Ahead, SendSeconds))
		{
			AheadAskedAt = SendSeconds;
		}
		if (UnknownAskedAt < 0.0 && FRTSNetRosterResyncRule::TryTakeRequest(Unknown, SendSeconds))
		{
			UnknownAskedAt = SendSeconds;
		}
	}
	TestTrue(TEXT("batches ahead of the roster come to ask at the pace of a standing soldier"),
	         AheadAskedAt >= StartSeconds + FRTSNetRosterResyncRule::AheadOfRosterSeconds
	         && AheadAskedAt <= StartSeconds + AskedBySeconds);
	TestTrue(TEXT("and so do batches for an unknown slot"),
	         UnknownAskedAt >= StartSeconds + FRTSNetRosterResyncRule::UnknownSlotSeconds
	         && UnknownAskedAt <= StartSeconds + AskedBySeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPassedOverAsksTest, "RTS.Net.State.Roster.PassedOverAsksForRoster",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPassedOverAsksTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	using namespace RTSNetRosterRepairTimingTestsPrivate;
	// A shown soldier whose every entry is passed over as "of an earlier roster": what a client that counted
	// more roster messages than the host sees, with nothing else to tell it.
	FRosterBench Bench;
	Bench.Client.SetLocalSeconds(StartSeconds);
	HideAndShow(Bench);
	ReadEarlierBatch(Bench, StartSeconds, 0);
	TestEqual(TEXT("the entry is passed over"), Bench.Client.GetTable().GetStats().EntriesPassedOverNotHidden, 1ll);
	ReadEarlierBatch(Bench, StartSeconds + 0.5 * FRTSNetRosterResyncRule::PassedOverSeconds, 1);
	TestFalse(TEXT("a short stretch of it asks for nothing"),
	          Bench.Client.TryTakeRosterRequest(StartSeconds + 0.5 * FRTSNetRosterResyncRule::PassedOverSeconds));
	ReadEarlierBatch(Bench, LateSeconds, 2);
	TestTrue(TEXT("a stretch of the whole wait asks for the roster"), Bench.Client.TryTakeRosterRequest(LateSeconds)
	         && Bench.Client.GetStats().RosterAskedForPassedOver == 1);

	// An entry that is taken between them: the passed-over ones were only late.
	FRosterBench LateBench;
	LateBench.Client.SetLocalSeconds(StartSeconds);
	HideAndShow(LateBench);
	ReadEarlierBatch(LateBench, StartSeconds, 0);
	LateBench.ReadBatch(FirstX, 1);
	ReadEarlierBatch(LateBench, LateSeconds, 2);
	TestFalse(TEXT("an entry that was taken ends the stretch"), LateBench.Client.TryTakeRosterRequest(LateSeconds));

	// A hidden soldier's entries are passed over for as long as it is hidden; that asks for nothing.
	FRosterBench HiddenBench;
	HiddenBench.Client.SetLocalSeconds(StartSeconds);
	HiddenBench.BuildAndDeliverAll();
	HiddenBench.Host.SetSoldierHidden(HiddenBench.SquadId, HiddenBench.Slot, true);
	HiddenBench.BuildAndDeliverAll();
	HiddenBench.ReadBatch(FirstX, 0);
	HiddenBench.Client.SetLocalSeconds(LateSeconds);
	HiddenBench.ReadBatch(FirstX, 1);
	HiddenBench.Client.CheckSoldiersNeverTaken(LateSeconds);
	TestTrue(TEXT("a hidden soldier asks for nothing"), not HiddenBench.Client.TryTakeRosterRequest(LateSeconds)
	         && HiddenBench.Client.GetTable().GetStats().EntriesPassedOverNotHidden == 0
	         && HiddenBench.Client.GetTable().GetStats().EntriesOfEarlierRoster == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetNeverTakenAsksTest, "RTS.Net.State.Roster.NeverTakenAsksForRoster",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetNeverTakenAsksTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	using namespace RTSNetRosterRepairTimingTestsPrivate;
	// A soldier that stands gets one entry and no second: the host takes the passed-over one for delivered.
	// The frame notices a shown soldier that never took an entry.
	FRosterBench StandingBench;
	StandingBench.Client.SetLocalSeconds(StartSeconds);
	HideAndShow(StandingBench);
	ReadEarlierBatch(StandingBench, StartSeconds, 0);
	StandingBench.Client.CheckSoldiersNeverTaken(StartSeconds + 0.5 * FRTSNetRosterResyncRule::PassedOverSeconds);
	TestFalse(TEXT("one passed-over entry asks for nothing at first"),
	          StandingBench.Client.TryTakeRosterRequest(StartSeconds + 0.5 * FRTSNetRosterResyncRule::PassedOverSeconds));
	StandingBench.Client.CheckSoldiersNeverTaken(LateSeconds);
	TestTrue(TEXT("a shown soldier that never took an entry asks after the wait, with one passed-over entry"),
	         StandingBench.Client.TryTakeRosterRequest(LateSeconds) && StandingBench.Client.GetStats().RosterAskedForPassedOver == 1);

	// The other order: the soldier has its entry, and one of the slot's earlier use arrives after it.
	FRosterBench ReorderedBench;
	ReorderedBench.Client.SetLocalSeconds(StartSeconds);
	HideAndShow(ReorderedBench);
	ReorderedBench.ReadBatch(FirstX, 1);
	ReadEarlierBatch(ReorderedBench, StartSeconds, 0);
	ReorderedBench.Client.CheckSoldiersNeverTaken(LateSeconds);
	TestFalse(TEXT("a late entry of the earlier use after the soldier's own asks for nothing"),
	          ReorderedBench.Client.TryTakeRosterRequest(LateSeconds));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHeldBatchesInOrderTest, "RTS.Net.State.Roster.HeldBatchesInOrder",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHeldBatchesInOrderTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	using namespace RTSNetRosterRepairTimingTestsPrivate;
	constexpr uint16 FirstSequence = 10;
	// Two batches overtake the roster message they were built under.
	FRosterBench Bench;
	Bench.Client.SetLocalSeconds(StartSeconds);
	Bench.BuildAndDeliverAll();
	uint8 SecondSlot = 0;
	Bench.Host.TryAddSoldier(Bench.SquadId, RiflemanPath, Bench.HostSeconds, SecondSlot);
	Bench.Build();
	TestFalse(TEXT("the first batch ahead is kept"), Bench.ReadBatch(FirstX, FirstSequence));
	TestFalse(TEXT("and the second"), Bench.ReadBatch(SecondX, FirstSequence + 1));
	TestEqual(TEXT("both wait"), Bench.Client.GetHeldBatches().Num(), 2);
	Bench.Deliver();
	TestTrue(TEXT("the message reads both"), Bench.Client.GetStats().HeldBatchesRead == 2
	         && Bench.Client.GetHeldBatches().Num() == 0);
	TestTrue(TEXT("in the order they came: the soldier ends where the later one has it"),
	         GetEndsAt(Bench.Client.GetTable(), Bench.GetSlotId(), SecondX, FirstSequence + 1));
	const int64 NumStaleBefore = Bench.Client.GetTable().GetStats().PredictionsStale;
	Bench.ReadBatch(ThirdX, FirstSequence - 1);
	TestTrue(TEXT("a batch older than both that arrives after them changes nothing"),
	         GetEndsAt(Bench.Client.GetTable(), Bench.GetSlotId(), SecondX, FirstSequence + 1)
	         && Bench.Client.GetTable().GetStats().PredictionsStale == NumStaleBefore + 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHeldBatchClockTest, "RTS.Net.State.Roster.HeldBatchOfOtherClock",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHeldBatchClockTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	using namespace RTSNetRosterRepairTimingTestsPrivate;
	constexpr uint8 OldClockEpoch = 4;
	constexpr uint8 NewClockEpoch = 5;
	// A batch is kept, then the host's clock starts again before the roster message arrives.
	FRosterBench Bench;
	Bench.Client.SetLocalSeconds(StartSeconds);
	Bench.Client.NoteClockEpoch(OldClockEpoch);
	Bench.BuildAndDeliverAll();
	uint8 SecondSlot = 0;
	Bench.Host.TryAddSoldier(Bench.SquadId, RiflemanPath, Bench.HostSeconds, SecondSlot);
	Bench.Build();
	const TArray<uint8> Batch = MakeBatch(Bench.Host.GetGeneration(), Bench.GetSlotId(), SecondX, 0, Bench.Grid);
	Bench.Client.ReadMoveBatch(Batch.GetData(), Batch.Num(), 1, StampMs, OldClockEpoch);
	TestTrue(TEXT("the batch is kept with its clock"), Bench.Client.GetHeldBatches().Num() == 1
	         && Bench.Client.GetHeldBatches().Get(0).ClockEpoch == OldClockEpoch);
	Bench.Client.NoteClockEpoch(NewClockEpoch);
	TestEqual(TEXT("a new time base drops what was kept"), Bench.Client.GetHeldBatches().Num(), 0);

	// The other order: the batch is of a time base the client's frame has not seen yet.
	FRosterBench EarlyBench;
	EarlyBench.Client.SetLocalSeconds(StartSeconds);
	EarlyBench.Client.NoteClockEpoch(OldClockEpoch);
	EarlyBench.BuildAndDeliverAll();
	EarlyBench.Host.TryAddSoldier(EarlyBench.SquadId, RiflemanPath, EarlyBench.HostSeconds, SecondSlot);
	EarlyBench.Build();
	const TArray<uint8> EarlyBatch = MakeBatch(EarlyBench.Host.GetGeneration(), EarlyBench.GetSlotId(), SecondX, 0, EarlyBench.Grid);
	EarlyBench.Client.ReadMoveBatch(EarlyBatch.GetData(), EarlyBatch.Num(), 1, StampMs, NewClockEpoch);
	EarlyBench.Deliver();
	TestTrue(TEXT("a kept batch of another time base is dropped, not read"),
	         EarlyBench.Client.GetStats().HeldBatchesOfOtherClock == 1 && EarlyBench.Client.GetStats().HeldBatchesRead == 0
	         && not GetHasKeyframeAt(EarlyBench.Client.GetTable(), EarlyBench.GetSlotId(), SecondX));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEntryWithoutSlotTest, "RTS.Net.State.Roster.EntryWithoutSlotId",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEntryWithoutSlotTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterRepairTestsPrivate;
	using namespace RTSNetRosterRepairTimingTestsPrivate;
	FRTSNetUnitId NoSlotId;
	NoSlotId.Value = UnitIdThatIsNoSlot;
	FRTSNetSquadSlotId Unused;
	TestFalse(TEXT("the unit id of the test names no squad slot"), FRTSNetSquadSlotId::TryFromUnitId(NoSlotId, Unused));

	FRosterBench Bench;
	FRTSMoveKeyframe Keyframe;
	Keyframe.TimeSeconds = StampSeconds;
	Keyframe.Position = FVector(FirstX, 200.0, 40.0);
	FRTSMovePrediction Prediction;
	Prediction.AddKeyframe(Keyframe);
	uint8 EntryBytes[FRTSNetMoveEntry::MaxEntryBytes] = {};
	const int32 NumEntryBytes = FRTSNetMoveEntry::Write(NoSlotId, Prediction, Bench.Grid, StampMs, EntryBytes);
	TestTrue(TEXT("the entry can be written"), NumEntryBytes > 0);
	FRTSNetClientSoldierTable Table;
	const bool bMayBeAcknowledged = Table.ReadMoveBatch(EntryBytes, FMath::Max(NumEntryBytes, 0), 1, Bench.Grid, StampMs, false, 0.0);
	TestFalse(TEXT("a batch with such an entry is not acknowledged"), bMayBeAcknowledged);
	TestTrue(TEXT("no squad is noted as unknown for it: there is none"),
	         Table.GetUnknownSquadIdsOfLastBatch().Num() == 0 && Table.GetStats().EntriesWithoutSlotId == 1
	         && Table.GetStats().EntriesForUnknownSlot == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetWireVerdictTest, "RTS.Net.State.Wire.Verdict",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetWireVerdictTest::RunTest(const FString& Parameters)
{
	const FRTSNetWireSetup Same;
	TestTrue(TEXT("the values of the same build are usable"), Same.GetVerdict() == ERTSNetWireVerdict::Usable);
	FRTSNetWireSetup Newer;
	Newer.ProtocolVersion = FRTSNetWireSetup::CurrentProtocolVersion + 1;
	TestTrue(TEXT("a host of a later protocol is refused"), Newer.GetVerdict() == ERTSNetWireVerdict::OtherProtocol);
	FRTSNetWireSetup Older;
	Older.ProtocolVersion = FRTSNetWireSetup::CurrentProtocolVersion - 1;
	TestTrue(TEXT("and one of an earlier protocol"), Older.GetVerdict() == ERTSNetWireVerdict::OtherProtocol);
	FRTSNetWireSetup NoGrid;
	NoGrid.StepXYCm = 0.f;
	TestTrue(TEXT("values that give no grid are refused"), NoGrid.GetVerdict() == ERTSNetWireVerdict::NoGrid);
	NoGrid.ProtocolVersion = FRTSNetWireSetup::CurrentProtocolVersion + 1;
	TestTrue(TEXT("the protocol is judged first"), NoGrid.GetVerdict() == ERTSNetWireVerdict::OtherProtocol);

	// What the clients' readers do with the same values agrees with the verdict.
	FRTSNetClientSquads Squads;
	TestTrue(TEXT("the squads reader takes usable values"), Squads.SetWireSetup(Same));
	FRTSNetClientSquads RefusingSquads;
	TestFalse(TEXT("and refuses another protocol"), RefusingSquads.SetWireSetup(Newer));
	return true;
}

#endif
