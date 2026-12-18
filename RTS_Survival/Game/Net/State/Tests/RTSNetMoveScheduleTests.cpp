// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the order of the host's move pass when the transport cannot carry every entry (FRTSNetMoveSender,
// FRTSNetMoveScheduleRule, FRTSNetMoveWatchRule): that the unit that waits longest goes first whatever its
// place in the rows, that a unit the client sees goes before one it does not and the unseen one still is not
// left waiting more than the grace longer, that the time between two entries of a unit stretches by the same
// amount for every unit of both senders, and that a shortage leaves one entry per unit to send and no more.
// The numbers are those of Tools/Multiplayer/move_schedule_model.py at a smaller scale.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"
#include "RTS_Survival/Game/Net/State/RTSNetSendBudget.h"

namespace RTSNetMoveScheduleTestsPrivate
{
	// A standing unit's entry behind a two-byte id is 15 bytes: 59 of them fill a batch (RTSNetMoveSenderTests).
	constexpr int32 EntriesPerBatch = 59;
	constexpr double FrameSeconds = 0.016;
	constexpr double StartSeconds = 10.0;

	FRTSNetUnitId MakeId(const uint64 Value)
	{
		FRTSNetUnitId UnitId;
		UnitId.Value = Value;
		return UnitId;
	}

	struct FSentUnit
	{
		uint64 UnitId = 0;
		FVector Position = FVector::ZeroVector;
		int32 PassIndex = 0;
		bool bIsOfSecondSender = false;
	};

	/** Takes batches through the real batch writer and reads each back; the test says how many a pass may send. */
	struct FScheduleSink : IRTSNetMoveBatchSink
	{
		FRTSNetMoveBatchWriter Writer;
		FRTSWirePositionGrid Grid;
		TArray<FSentUnit> Sent;
		uint16 NextBatchNumber = 0;
		// Sends still allowed in the running pass; negative for no limit.
		int32 NumSendsAllowed = -1;
		int32 NumBatchesSent = 0;
		int32 PassIndex = 0;
		bool bNextBatchIsOfSecondSender = false;
		bool bHadUnreadableBatch = false;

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
				return false;
			}
			NumSendsAllowed -= NumSendsAllowed > 0 ? 1 : 0;
			ReadBatch(Writer.GetPayload());
			OutBatchNumber = NextBatchNumber;
			++NextBatchNumber;
			++NumBatchesSent;
			return true;
		}

		void ReadBatch(const TArray<uint8>& Payload)
		{
			FRTSNetBatchHeader Header;
			const uint8* EntryBytes = nullptr;
			int32 NumEntryBytes = 0;
			if (not FRTSNetMoveBatchReader::TryRead(Payload.GetData(), Payload.Num(), Header, EntryBytes, NumEntryBytes))
			{
				bHadUnreadableBatch = true;
				return;
			}
			int32 Offset = 0;
			for (int32 EntryIndex = 0; EntryIndex < Header.EntryCount; ++EntryIndex)
			{
				FRTSNetUnitId UnitId;
				FRTSMovePrediction Prediction;
				int32 NumBytesRead = 0;
				if (not FRTSNetMoveEntry::TryRead(EntryBytes + Offset, NumEntryBytes - Offset, Grid, Header.HostStampMs,
				                                  UnitId, Prediction, NumBytesRead) || Prediction.NumKeyframes < 1)
				{
					bHadUnreadableBatch = true;
					return;
				}
				Offset += NumBytesRead;
				FSentUnit& SentUnit = Sent.AddDefaulted_GetRef();
				SentUnit.UnitId = UnitId.Value;
				SentUnit.Position = Prediction.Keyframes[0].Position;
				SentUnit.PassIndex = PassIndex;
				SentUnit.bIsOfSecondSender = bNextBatchIsOfSecondSender;
			}
		}
	};

	/** A sender with standing units the test moves by hand; a unit that was moved is owed an entry. */
	struct FScheduleForce
	{
		FRTSNetMoveSender Sender;
		TArray<FRTSUnitMoveState> States;
		uint64 FirstUnitId = 0;

		FScheduleForce(const uint64 InFirstUnitId, const int32 NumUnits, const FRTSWirePositionGrid& Grid)
			: FirstUnitId(InFirstUnitId)
		{
			Sender.SetWireGrid(Grid);
			for (int32 Index = 0; Index < NumUnits; ++Index)
			{
				Sender.AddUnit(MakeId(FirstUnitId + Index), 0.0);
				FRTSUnitMoveState& State = States.AddDefaulted_GetRef();
				State.Position = FVector(0.0, 500.0 * (Index + 1), 100.0);
				State.YawDegrees = 90.f;
			}
		}

		void MoveUnit(const int32 Index) { States[Index].Position.X += 100.0; }

		void MoveAll()
		{
			for (int32 Index = 0; Index < States.Num(); ++Index)
			{
				MoveUnit(Index);
			}
		}

		void SetStates(const double NowSeconds)
		{
			Sender.BeginFrame();
			for (int32 Index = 0; Index < States.Num(); ++Index)
			{
				States[Index].TimeSeconds = NowSeconds;
				Sender.SetUnitState(MakeId(FirstUnitId + Index), States[Index]);
			}
		}
	};

	struct FScheduleBench
	{
		FRTSWirePositionGrid Grid;
		FScheduleSink Sink;
		double NowSeconds = StartSeconds;
		// Time between two passes.
		double PassSeconds = FrameSeconds;

		FScheduleBench()
		{
			const FRTSNetWireSetup Setup;
			Setup.MakeGrid(Grid);
			Sink.Grid = Grid;
		}

		void RunPass(FScheduleForce& Force, const int32 NumSendsAllowed)
		{
			Sink.NumSendsAllowed = NumSendsAllowed;
			Sink.bNextBatchIsOfSecondSender = false;
			Force.SetStates(NowSeconds);
			Force.Sender.RunPass(NowSeconds, Sink);
			EndPass();
		}

		void RunPassOfTwo(FScheduleForce& First, FScheduleForce& Second, const int32 NumSendsAllowed,
		                  const bool bFirstGoesOnTie)
		{
			Sink.NumSendsAllowed = NumSendsAllowed;
			First.SetStates(NowSeconds);
			Second.SetStates(NowSeconds);
			FScheduleSink& SinkRef = Sink;
			FRTSNetMoveSender::RunPassesTogether(First.Sender, Second.Sender, NowSeconds, bFirstGoesOnTie, Sink,
			                                     [&SinkRef](const bool bIsSecond)
			                                     {
				                                     SinkRef.bNextBatchIsOfSecondSender = bIsSecond;
			                                     });
			EndPass();
		}

		/** @brief Sends every unit its first entry and reports all of it, so that no unit is owed anything. */
		void Settle(FScheduleForce& Force)
		{
			const int32 FirstBatch = Sink.NextBatchNumber;
			RunPass(Force, -1);
			FRTSNetAckedBatches Acked;
			for (int32 BatchNumber = Sink.NextBatchNumber - 1; BatchNumber >= FirstBatch; --BatchNumber)
			{
				Acked.BatchNumbers[Acked.Num++] = static_cast<uint16>(BatchNumber);
			}
			Force.Sender.NoteBatchesAcked(Acked, NowSeconds);
			Sink.Sent.Reset();
		}

	private:
		void EndPass()
		{
			NowSeconds += PassSeconds;
			++Sink.PassIndex;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveScheduleOldestFirstTest, "RTS.Net.State.MoveSchedule.OldestFirst",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveScheduleOldestFirstTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveScheduleTestsPrivate;
	constexpr int32 NumUnits = 200;
	constexpr uint64 FirstId = 1000;
	FScheduleBench Bench;
	FScheduleForce Force(FirstId, NumUnits, Bench.Grid);
	Bench.Settle(Force);
	// The even units are owed an entry in a pass that sends nothing; the odd units one pass later.
	for (int32 Index = 0; Index < NumUnits; Index += 2)
	{
		Force.MoveUnit(Index);
	}
	Bench.RunPass(Force, 0);
	TestEqual(TEXT("units left waiting by the pass that sent nothing"), Force.Sender.GetStats().UnitsLeftInLastPass, 100);
	for (int32 Index = 1; Index < NumUnits; Index += 2)
	{
		Force.MoveUnit(Index);
	}
	// One batch: in the order of the rows it would hold 30 even and 29 odd units.
	Bench.RunPass(Force, 1);
	TestEqual(TEXT("entries in the first batch"), Bench.Sink.Sent.Num(), EntriesPerBatch);
	for (int32 Index = 0; Index < Bench.Sink.Sent.Num(); ++Index)
	{
		const uint64 ExpectedId = FirstId + 2 * Index;
		if (Bench.Sink.Sent[Index].UnitId != ExpectedId)
		{
			AddError(FString::Printf(TEXT("entry %d is unit %llu, expected the even unit %llu that waits longer"),
			                         Index, Bench.Sink.Sent[Index].UnitId, ExpectedId));
		}
	}
	// The second batch: the 41 even units left, then odd ones.
	Bench.RunPass(Force, 1);
	TestEqual(TEXT("entries after two batches"), Bench.Sink.Sent.Num(), 2 * EntriesPerBatch);
	for (int32 Index = EntriesPerBatch; Index < Bench.Sink.Sent.Num(); ++Index)
	{
		// Among the odd units, which all wait equally long, the rows decide, from the first unit the pass
		// before left unserved (118): 119 leads.
		const uint64 ExpectedId = Index < 100 ? FirstId + 2 * Index : FirstId + 119 + 2 * (Index - 100);
		if (Bench.Sink.Sent[Index].UnitId != ExpectedId)
		{
			AddError(FString::Printf(TEXT("entry %d is unit %llu, expected %llu"), Index, Bench.Sink.Sent[Index].UnitId,
			                         ExpectedId));
		}
	}
	const FRTSNetMoveSendStats& Stats = Force.Sender.GetStats();
	TestTrue(TEXT("passes that were short are counted"), Stats.PassesShort == 3 && Stats.PassesOrdered >= 2);
	TestEqual(TEXT("entries deferred over the three passes"), static_cast<int32>(Stats.EntriesDeferred),
	          100 + (200 - EntriesPerBatch) + (200 - 2 * EntriesPerBatch));
	TestFalse(TEXT("every batch could be read"), Bench.Sink.bHadUnreadableBatch);
	// The longest wait of what was sent: the even units of the second batch waited two passes.
	TestTrue(TEXT("longest wait of a sent entry is two passes"),
	         FMath::IsNearlyEqual(Force.Sender.GetWatchedWaits().GetLongestWaitSeconds(), 2.0 * FrameSeconds, 1e-9));
	// The measure the smoke run judges (SCHED ahead_ms): the two passes that sent and left entries sent none
	// that had waited less long than one they left.
	TestEqual(TEXT("passes that sent and left entries"),
	          static_cast<int32>(Force.Sender.GetWatchedWaits().GetNumPassesWithSentAndLeft()), 2);
	TestTrue(TEXT("no entry was sent ahead of one that waited longer"),
	         Force.Sender.GetWatchedWaits().GetLongestSentAheadSeconds() <= 1e-9);
	return true;
}

namespace RTSNetMoveScheduleTestsPrivate
{
	/** The even units stand ahead of a camera at the origin that looks along +Y, the odd ones behind it. */
	void MoveAllAlongTheView(FScheduleForce& Force)
	{
		for (int32 Index = 0; Index < Force.States.Num(); ++Index)
		{
			Force.States[Index].Position.Y += Index % 2 == 0 ? 100.0 : -100.0;
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveScheduleWatchedFirstTest, "RTS.Net.State.MoveSchedule.WatchedFirst",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveScheduleWatchedFirstTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveScheduleTestsPrivate;
	constexpr int32 NumUnits = 200;
	constexpr int32 NumWatched = 100;
	constexpr uint64 FirstId = 1000;
	constexpr int32 NumPasses = 125;
	FScheduleBench Bench;
	FScheduleForce Force(FirstId, NumUnits, Bench.Grid);
	// The client looks along +Y from the origin; the odd units stand behind it.
	FRTSNetMoveWatchRule Rule = FRTSNetMoveWatchRule::Make(FVector(0.0, 0.0, 100.0), FVector(0.0, 1.0, 0.0),
	                                                       FMath::Cos(FMath::DegreesToRadians(30.0)), 0.0);
	TestTrue(TEXT("the rule has a view"), Rule.bHasView);
	for (int32 Index = 1; Index < NumUnits; Index += 2)
	{
		Force.States[Index].Position.Y = -Force.States[Index].Position.Y;
	}
	TestTrue(TEXT("a unit ahead is watched, one behind is not"),
	         Rule.GetIsWatched(Force.States[0].Position) && not Rule.GetIsWatched(Force.States[1].Position));
	Force.Sender.SetWatchRule(Rule);
	Bench.Settle(Force);
	const double ShortageStartSeconds = Bench.NowSeconds;
	// Every unit moves in every pass and one batch goes out per pass: the 100 watched units alone ask for more
	// than the 59 a pass carries.
	TArray<int32> SendsPerUnit;
	TArray<int32> FirstPassOfUnit;
	SendsPerUnit.SetNumZeroed(NumUnits);
	FirstPassOfUnit.Init(INDEX_NONE, NumUnits);
	const int32 FirstPass = Bench.Sink.PassIndex;
	for (int32 Pass = 0; Pass < NumPasses; ++Pass)
	{
		// Straight away from the camera, each on its own side of it: a unit that moved across the view would
		// leave the cone after a few passes and count as unseen from then on.
		MoveAllAlongTheView(Force);
		Bench.RunPass(Force, 1);
	}
	for (const FSentUnit& SentUnit : Bench.Sink.Sent)
	{
		const int32 Index = static_cast<int32>(SentUnit.UnitId - FirstId);
		++SendsPerUnit[Index];
		FirstPassOfUnit[Index] = FirstPassOfUnit[Index] == INDEX_NONE ? SentUnit.PassIndex - FirstPass : FirstPassOfUnit[Index];
	}
	// The first two passes hold the 100 watched units and nobody else until they are through.
	for (int32 Index = 0; Index < NumWatched && Index < Bench.Sink.Sent.Num(); ++Index)
	{
		if ((Bench.Sink.Sent[Index].UnitId - FirstId) % 2 != 0)
		{
			AddError(FString::Printf(TEXT("entry %d went to unit %llu the client does not see"), Index,
			                         Bench.Sink.Sent[Index].UnitId));
		}
	}
	int32 FewestWatched = MAX_int32;
	int32 FewestUnseen = MAX_int32;
	int32 MostUnseen = 0;
	int32 LatestFirstUnseenPass = 0;
	for (int32 Index = 0; Index < NumUnits; ++Index)
	{
		const bool bIsWatched = Index % 2 == 0;
		FewestWatched = bIsWatched ? FMath::Min(FewestWatched, SendsPerUnit[Index]) : FewestWatched;
		FewestUnseen = bIsWatched ? FewestUnseen : FMath::Min(FewestUnseen, SendsPerUnit[Index]);
		MostUnseen = bIsWatched ? MostUnseen : FMath::Max(MostUnseen, SendsPerUnit[Index]);
		LatestFirstUnseenPass = bIsWatched ? LatestFirstUnseenPass : FMath::Max(LatestFirstUnseenPass, FirstPassOfUnit[Index]);
	}
	// 125 passes of 59 entries: a watched unit waits a pass or two, so it has dozens of entries (70 in the
	// model); an unseen unit is sent every (watched wait + grace), 0.53 s here, so it has 3: few, but every one
	// of them has some: nobody starves. (This assertion failed once: the units then moved across the view and
	// 13 of the watched ones left the cone after a few passes; move_pass_model.py t2 shows both.)
	TestTrue(TEXT("every unseen unit was sent"), FewestUnseen >= 1);
	TestTrue(TEXT("a watched unit is sent far more often than an unseen one"), FewestWatched > 4 * MostUnseen);
	// The bound of the rule: an unseen unit waits at most the grace longer than the longest waiting watched one,
	// and a pass or two for its place in the batch.
	const double LongestWatched = Force.Sender.GetWatchedWaits().GetLongestWaitSeconds();
	const double LongestUnseen = FMath::Max(Force.Sender.GetUnseenWaits().GetLongestWaitSeconds(),
	                                        Force.Sender.GetUnseenWaits().GetLongestUnsentSeconds());
	TestTrue(TEXT("a watched unit waits a few passes at most"), LongestWatched <= 4.0 * FrameSeconds);
	TestTrue(TEXT("an unseen unit waits no more than the grace longer"),
	         LongestUnseen <= LongestWatched + FRTSNetMoveScheduleRule::UnseenGraceSeconds + 4.0 * FrameSeconds);
	TestTrue(TEXT("an unseen unit does wait about the grace"),
	         LongestUnseen >= FRTSNetMoveScheduleRule::UnseenGraceSeconds - FrameSeconds);
	TestTrue(TEXT("every unseen unit had its first entry within the bound"),
	         LatestFirstUnseenPass * FrameSeconds
	         <= FRTSNetMoveScheduleRule::UnseenGraceSeconds + 8.0 * FrameSeconds);
	TestTrue(TEXT("the shortage lasted longer than the grace"),
	         Bench.NowSeconds - ShortageStartSeconds > 2.0 * FRTSNetMoveScheduleRule::UnseenGraceSeconds);
	const FRTSNetMoveSendStats& Stats = Force.Sender.GetStats();
	TestTrue(TEXT("sent entries are counted by what the client saw"),
	         Stats.EntriesSentWatched + Stats.EntriesSentUnseen == Stats.EntriesSent && Stats.EntriesSentUnseen > 0);

	// Every unit kept its side of the view to the end: what was counted as watched was watched.
	TestTrue(TEXT("the units did not leave their side of the view"),
	         Rule.GetIsWatched(Force.States[0].Position) && not Rule.GetIsWatched(Force.States[1].Position)
	         && Rule.GetIsWatched(Force.States[NumUnits - 2].Position)
	         && not Rule.GetIsWatched(Force.States[NumUnits - 1].Position));
	TestEqual(TEXT("a shortage the watched units hardly feel leaves the grace at its least"),
	          Force.Sender.GetUnseenGraceSeconds(), FRTSNetMoveScheduleRule::UnseenGraceSeconds);

	// A deep shortage: 50 ms a pass and one batch every fourth pass, so the watched units wait about 0.4 s
	// themselves. With the grace fixed at 0.5 s the unseen units had 19 or 20 entries where the watched had 38 to
	// 41 (move_pass_model.py t4, GRACE_WAITS=0); with the grace at twice the watched wait they have 15 or 16
	// against 42 to 45, and the longest watched wait falls from 0.75 s to 0.55 s.
	FScheduleBench DeepBench;
	DeepBench.PassSeconds = 0.05;
	FScheduleForce DeepForce(FirstId, NumUnits, DeepBench.Grid);
	for (int32 Index = 1; Index < NumUnits; Index += 2)
	{
		DeepForce.States[Index].Position.Y = -DeepForce.States[Index].Position.Y;
	}
	DeepForce.Sender.SetWatchRule(Rule);
	DeepBench.Settle(DeepForce);
	double LargestGrace = 0.0;
	for (int32 Pass = 0; Pass < 400; ++Pass)
	{
		MoveAllAlongTheView(DeepForce);
		DeepBench.RunPass(DeepForce, Pass % 4 == 0 ? 1 : 0);
		LargestGrace = FMath::Max(LargestGrace, DeepForce.Sender.GetUnseenGraceSeconds());
	}
	TArray<int32> DeepSends;
	DeepSends.SetNumZeroed(NumUnits);
	for (const FSentUnit& SentUnit : DeepBench.Sink.Sent)
	{
		++DeepSends[static_cast<int32>(SentUnit.UnitId - FirstId)];
	}
	int32 DeepFewestWatched = MAX_int32;
	int32 DeepFewestUnseen = MAX_int32;
	int32 DeepMostUnseen = 0;
	for (int32 Index = 0; Index < NumUnits; ++Index)
	{
		const bool bIsWatched = Index % 2 == 0;
		DeepFewestWatched = bIsWatched ? FMath::Min(DeepFewestWatched, DeepSends[Index]) : DeepFewestWatched;
		DeepFewestUnseen = bIsWatched ? DeepFewestUnseen : FMath::Min(DeepFewestUnseen, DeepSends[Index]);
		DeepMostUnseen = bIsWatched ? DeepMostUnseen : FMath::Max(DeepMostUnseen, DeepSends[Index]);
	}
	// The model's numbers are in the comment above; asserted is what the rule promises, with room.
	TestTrue(TEXT("deep shortage: the grace grew past its least and stayed under its most"),
	         LargestGrace > 1.5 * FRTSNetMoveScheduleRule::UnseenGraceSeconds
	         && LargestGrace <= FRTSNetMoveScheduleRule::MaxUnseenGraceSeconds);
	TestTrue(TEXT("deep shortage: a watched unit is sent more than twice as often as an unseen one"),
	         DeepFewestWatched > 2 * DeepMostUnseen);
	// 20 s of shortage and never more than the most grace and the watched wait between two entries.
	TestTrue(TEXT("deep shortage: no unseen unit starves"), DeepFewestUnseen >= 6);
	const double DeepLongestWatched = DeepForce.Sender.GetWatchedWaits().GetLongestWaitSeconds();
	const double DeepLongestUnseen = FMath::Max(DeepForce.Sender.GetUnseenWaits().GetLongestWaitSeconds(),
	                                            DeepForce.Sender.GetUnseenWaits().GetLongestUnsentSeconds());
	TestTrue(TEXT("deep shortage: the watched units do wait"), DeepLongestWatched >= 0.3 && DeepLongestWatched <= 1.0);
	TestTrue(TEXT("deep shortage: an unseen unit is never held back more than the most grace behind the watched"),
	         DeepLongestUnseen <= DeepLongestWatched + FRTSNetMoveScheduleRule::MaxUnseenGraceSeconds
	         + 4.0 * DeepBench.PassSeconds);

	// Without a view everything counts as watched.
	const FRTSNetMoveWatchRule NoView;
	TestTrue(TEXT("no view: every place is watched"), NoView.GetIsWatched(FVector(-1.0e6, 0.0, 0.0)));
	// Close to the camera counts in any direction; a view wider than half a turn is no cone.
	const FRTSNetMoveWatchRule NearRule = FRTSNetMoveWatchRule::Make(FVector::ZeroVector, FVector(1.0, 0.0, 0.0),
	                                                                 FMath::Cos(FMath::DegreesToRadians(30.0)), 4000.0);
	TestTrue(TEXT("close behind the camera is watched"), NearRule.GetIsWatched(FVector(-3000.0, 0.0, 0.0)));
	TestFalse(TEXT("far behind the camera is not"), NearRule.GetIsWatched(FVector(-5000.0, 0.0, 0.0)));
	// Half the width is 30 degrees: the corner of a 4:3 screen lies 35.8 degrees out, the margin makes it 43.8.
	TestTrue(TEXT("40 degrees off the middle is inside the cone"),
	         NearRule.GetIsWatched(FVector(10000.0 * FMath::Cos(FMath::DegreesToRadians(40.0)),
	                                       10000.0 * FMath::Sin(FMath::DegreesToRadians(40.0)), 0.0)));
	TestFalse(TEXT("47 degrees off the middle is outside"),
	          NearRule.GetIsWatched(FVector(10000.0 * FMath::Cos(FMath::DegreesToRadians(47.0)),
	                                        10000.0 * FMath::Sin(FMath::DegreesToRadians(47.0)), 0.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveScheduleEvenStretchTest, "RTS.Net.State.MoveSchedule.EvenStretch",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveScheduleEvenStretchTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveScheduleTestsPrivate;
	// 60 vehicles and 300 soldiers in senders of their own, one batch of at most 59 entries per pass for both:
	// every unit of either sender is owed an entry in every pass and gets one every 360 / 59 = 6.1 passes or a
	// little less often. A pass is 50 ms here, so that the 100 ms a batch may reach ahead are two passes.
	constexpr int32 NumFirst = 60;
	constexpr int32 NumSecond = 300;
	constexpr uint64 FirstIdOfFirst = 1000;
	constexpr uint64 FirstIdOfSecond = 3000;
	constexpr int32 NumPasses = 200;
	constexpr int32 WarmUpPasses = 20;
	FScheduleBench Bench;
	Bench.PassSeconds = 0.05;
	FScheduleForce First(FirstIdOfFirst, NumFirst, Bench.Grid);
	FScheduleForce Second(FirstIdOfSecond, NumSecond, Bench.Grid);
	TArray<int32> LastPassOfUnit;
	TArray<int32> SendsPerUnit;
	LastPassOfUnit.Init(INDEX_NONE, NumFirst + NumSecond);
	SendsPerUnit.SetNumZeroed(NumFirst + NumSecond);
	int32 ShortestGap = MAX_int32;
	int32 LongestGap = 0;
	int32 NumRead = 0;
	for (int32 Pass = 0; Pass < NumPasses; ++Pass)
	{
		First.MoveAll();
		Second.MoveAll();
		Bench.RunPassOfTwo(First, Second, 1, Pass % 2 == 0);
		for (; NumRead < Bench.Sink.Sent.Num(); ++NumRead)
		{
			const FSentUnit& SentUnit = Bench.Sink.Sent[NumRead];
			const bool bIsOfSecond = SentUnit.UnitId >= FirstIdOfSecond;
			if (bIsOfSecond != SentUnit.bIsOfSecondSender)
			{
				AddError(FString::Printf(TEXT("unit %llu went out in a batch of the other sender"), SentUnit.UnitId));
			}
			const int32 Index = bIsOfSecond
				                    ? NumFirst + static_cast<int32>(SentUnit.UnitId - FirstIdOfSecond)
				                    : static_cast<int32>(SentUnit.UnitId - FirstIdOfFirst);
			if (LastPassOfUnit[Index] != INDEX_NONE && Pass >= WarmUpPasses)
			{
				ShortestGap = FMath::Min(ShortestGap, Pass - LastPassOfUnit[Index]);
				LongestGap = FMath::Max(LongestGap, Pass - LastPassOfUnit[Index]);
			}
			LastPassOfUnit[Index] = Pass;
			++SendsPerUnit[Index];
		}
	}
	// A batch holds entries of one sender, so a batch is not always full where one sender's turn ends: the
	// gaps are six to eight passes for every unit of both. Batches filled without the reach-ahead limit give
	// a vehicle an entry every two passes (move_schedule_model.py).
	TestTrue(TEXT("shortest gap between two entries of a unit"), ShortestGap >= 6);
	TestTrue(TEXT("longest gap between two entries of a unit"), LongestGap <= 8);
	int32 Fewest = MAX_int32;
	int32 Most = 0;
	for (const int32 Sends : SendsPerUnit)
	{
		Fewest = FMath::Min(Fewest, Sends);
		Most = FMath::Max(Most, Sends);
	}
	TestTrue(TEXT("no unit of either sender is sent much more often than another"), Fewest >= 25 && Most - Fewest <= 5);
	TestFalse(TEXT("every batch could be read"), Bench.Sink.bHadUnreadableBatch);
	// The spread of the waits within a stretch of a second is small against the wait itself.
	const FRTSNetWaitWindow::FStretch& Stretch = Second.Sender.GetWatchedWaits().GetLast();
	TestTrue(TEXT("a stretch of waits was closed"), Second.Sender.GetWatchedWaits().GetNumStretchesClosed() >= 2
	         && Stretch.NumSentWhenShort > 0);
	TestTrue(TEXT("the waits of one stretch lie within three passes of each other"),
	         Stretch.MaxWaitSeconds - Stretch.MinWaitWhenShortSeconds <= 3.0 * Bench.PassSeconds + 1e-9);
	// Across the two senders an entry may go ahead of one of the other by the reach of a batch, no further.
	TestTrue(TEXT("passes of the two senders that sent and left entries were judged"),
	         Second.Sender.GetWatchedWaits().GetNumPassesWithSentAndLeft() > 0);
	TestTrue(TEXT("no entry of either sender went further ahead than a batch may reach"),
	         Second.Sender.GetWatchedWaits().GetLongestSentAheadSeconds()
	         <= FRTSNetMoveScheduleRule::MaxJumpAheadSeconds + 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveScheduleNoBacklogTest, "RTS.Net.State.MoveSchedule.NoBacklog",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveScheduleNoBacklogTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveScheduleTestsPrivate;
	constexpr int32 NumUnits = 200;
	constexpr uint64 FirstId = 1000;
	constexpr int32 ShortagePasses = 40;
	FScheduleBench Bench;
	FScheduleForce Force(FirstId, NumUnits, Bench.Grid);
	Bench.Settle(Force);
	// Forty passes in which every unit moves and nothing can be sent.
	for (int32 Pass = 0; Pass < ShortagePasses; ++Pass)
	{
		Force.MoveAll();
		Bench.RunPass(Force, 0);
	}
	TestEqual(TEXT("nothing went out during the shortage"), Bench.Sink.Sent.Num(), 0);
	TestEqual(TEXT("every unit waits"), Force.Sender.GetStats().UnitsLeftInLastPass, NumUnits);
	TestTrue(TEXT("the oldest unsent entry is as old as the shortage"),
	         FMath::IsNearlyEqual(Force.Sender.GetWatchedWaits().GetLongestUnsentSeconds(),
	                              (ShortagePasses - 1) * FrameSeconds, 1e-9));
	// The transport opens: one entry per unit, of where it is now, and nothing after it.
	const int32 BatchesBefore = Bench.Sink.NumBatchesSent;
	Bench.RunPass(Force, -1);
	TestEqual(TEXT("entries in the pass after the shortage"), Bench.Sink.Sent.Num(), NumUnits);
	TestEqual(TEXT("batches in the pass after the shortage"), Bench.Sink.NumBatchesSent - BatchesBefore, 4);
	for (int32 Index = 0; Index < Bench.Sink.Sent.Num(); ++Index)
	{
		const FSentUnit& SentUnit = Bench.Sink.Sent[Index];
		const int32 UnitIndex = static_cast<int32>(SentUnit.UnitId - FirstId);
		if (not Force.States.IsValidIndex(UnitIndex) || SentUnit.Position != Force.States[UnitIndex].Position)
		{
			AddError(FString::Printf(TEXT("entry %d of unit %llu is not the unit's newest place"), Index, SentUnit.UnitId));
		}
	}
	TestEqual(TEXT("nobody waits after it"), Force.Sender.GetStats().UnitsLeftInLastPass, 0);
	Bench.RunPass(Force, -1);
	Bench.RunPass(Force, -1);
	TestEqual(TEXT("nothing more goes out for units that stand"), Bench.Sink.Sent.Num(), NumUnits);

	// The same against the real budget: a shortage on a small budget, then units that stand. What goes out in
	// any second never exceeds the rate and one bucket, also right after the shortage.
	FRTSNetSendBudget Budget;
	constexpr double Rate = 4000.0;
	constexpr int32 LargestSend = FRTSNetMoveBatch::MaxBatchBytes + 16;
	Budget.SetRate(Rate, Rate, LargestSend);
	struct FBudgetSink : FScheduleSink
	{
		FRTSNetSendBudget* Budget = nullptr;
		TArray<double> SendTimes;
		TArray<int32> SendBytes;
		double NowSeconds = 0.0;

		virtual bool TrySendMoveBatch(uint16& OutBatchNumber) override
		{
			const int32 NumBytes = Writer.GetPayload().Num() + 16;
			if (Budget->TryTake(ERTSNetSendClass::Movement, NumBytes, true) != ERTSNetSendBudgetResult::Taken)
			{
				return false;
			}
			SendTimes.Add(NowSeconds);
			SendBytes.Add(NumBytes);
			return FScheduleSink::TrySendMoveBatch(OutBatchNumber);
		}
	};
	FBudgetSink BudgetSink;
	BudgetSink.Grid = Bench.Grid;
	BudgetSink.Budget = &Budget;
	FScheduleForce Second(FirstId, NumUnits, Bench.Grid);
	double NowSeconds = StartSeconds;
	constexpr int32 MovingPasses = 250;
	constexpr int32 TotalPasses = 500;
	int32 PassesShortWhileStanding = 0;
	for (int32 Pass = 0; Pass < TotalPasses; ++Pass)
	{
		if (Pass < MovingPasses)
		{
			Second.MoveAll();
		}
		Budget.Refill(NowSeconds);
		BudgetSink.NowSeconds = NowSeconds;
		Second.SetStates(NowSeconds);
		const int64 ShortBefore = Second.Sender.GetStats().PassesShort;
		const int32 FirstNewBatch = BudgetSink.NextBatchNumber;
		Second.Sender.RunPass(NowSeconds, BudgetSink);
		// Every batch is reported at once: a resend for a unit that waits for its report is no part of this.
		FRTSNetAckedBatches Acked;
		for (int32 BatchNumber = FirstNewBatch; BatchNumber < BudgetSink.NextBatchNumber
		     && Acked.Num < FRTSNetAckedBatches::MaxBatches; ++BatchNumber)
		{
			Acked.BatchNumbers[Acked.Num++] = static_cast<uint16>(BatchNumber);
		}
		Second.Sender.NoteBatchesAcked(Acked, NowSeconds);
		// The last entries of the shortage need 200 * 15 bytes: under a second at this rate.
		const bool bIsLongAfter = Pass >= MovingPasses + 80;
		PassesShortWhileStanding += bIsLongAfter && Second.Sender.GetStats().PassesShort != ShortBefore ? 1 : 0;
		NowSeconds += FrameSeconds;
	}
	TestTrue(TEXT("the small budget was short while the units moved"), Second.Sender.GetStats().PassesShort > 100);
	TestEqual(TEXT("no pass is short once the last entries of the shortage went out"), PassesShortWhileStanding, 0);
	double MostBytesInOneSecond = 0.0;
	for (int32 FirstSend = 0; FirstSend < BudgetSink.SendTimes.Num(); ++FirstSend)
	{
		double Bytes = 0.0;
		for (int32 Send = FirstSend; Send < BudgetSink.SendTimes.Num()
		     && BudgetSink.SendTimes[Send] < BudgetSink.SendTimes[FirstSend] + 1.0; ++Send)
		{
			Bytes += BudgetSink.SendBytes[Send];
		}
		MostBytesInOneSecond = FMath::Max(MostBytesInOneSecond, Bytes);
	}
	TestTrue(TEXT("bytes in any one second stay within the rate and one bucket"),
	         MostBytesInOneSecond <= Rate + Budget.GetCapacityBytes() + 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveScheduleIntermittentTest, "RTS.Net.State.MoveSchedule.Intermittent",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveScheduleIntermittentTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveScheduleTestsPrivate;
	constexpr int32 PassBound = 8;
	constexpr int32 NumUnits = PassBound * EntriesPerBatch;
	constexpr int32 Intermittent = NumUnits - 1;
	FScheduleBench Bench;
	FScheduleForce Force(1000, NumUnits, Bench.Grid);
	Bench.Settle(Force);
	for (int32 Pass = 0; Pass < PassBound; ++Pass)
	{
		Force.MoveAll();
		// Two passes due and one inside tolerance, repeating through the rotation.
		Force.States[Intermittent].Position.X = Pass % 3 == 2 ? 0.0 : 100.0;
		Bench.RunPass(Force, 1);
	}
	TestFalse(TEXT("all batches readable"), Bench.Sink.bHadUnreadableBatch);
	TestEqual(TEXT("one complete rotation"), Bench.Sink.Sent.Num(), NumUnits);
	for (int32 Index = 0; Index < NumUnits; ++Index)
	{
		const FRTSMoveSendRecord* Record = Force.Sender.FindRecord(MakeId(Force.FirstUnitId + Index));
		if (not Record || Record->NextSequence != 2)
		{
			AddError(TEXT("each row, including the intermittent row, must be served exactly once"));
			return false;
		}
	}
	return true;
}

#endif
