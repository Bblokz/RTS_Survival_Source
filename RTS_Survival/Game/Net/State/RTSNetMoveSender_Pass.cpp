// Copyright (C) Bas Blokzijl - All rights reserved.

// The move pass of FRTSNetMoveSender: which units are owed an entry this frame, in which order the entries go
// out when the transport cannot carry all of them (FRTSNetMoveScheduleRule), and what a taken or refused batch
// does to the units' records.

#include "RTSNetMoveSender.h"

void FRTSNetMoveSender::RunPass(const double NowSeconds, IRTSNetMoveBatchSink& Sink)
{
	M_UnseenGraceSeconds = FRTSNetMoveScheduleRule::GetUnseenGraceSeconds(M_PassWatchedWaitSeconds);
	PreparePass(NowSeconds);
	while (SendNextBatch(NowSeconds, Sink) == ERTSNetMovePassStep::Sent)
	{
	}
	FinishPass(NowSeconds);
	NotePassOrders(*this, nullptr);
}

void FRTSNetMoveSender::NotePassOrders(FRTSNetMoveSender& First, FRTSNetMoveSender* const Second)
{
	for (int32 ClassIndex = 0; ClassIndex < NumPassOrderClasses; ++ClassIndex)
	{
		FPassOrder Order = First.M_PassOrder[ClassIndex];
		if (Second != nullptr)
		{
			const FPassOrder& Other = Second->M_PassOrder[ClassIndex];
			if (Other.bHasSent)
			{
				Order.YoungestSentWaitSeconds = Order.bHasSent
					                                ? FMath::Min(Order.YoungestSentWaitSeconds, Other.YoungestSentWaitSeconds)
					                                : Other.YoungestSentWaitSeconds;
			}
			if (Other.bHasLeft)
			{
				Order.OldestLeftWaitSeconds = Order.bHasLeft
					                              ? FMath::Max(Order.OldestLeftWaitSeconds, Other.OldestLeftWaitSeconds)
					                              : Other.OldestLeftWaitSeconds;
			}
			Order.bHasSent = Order.bHasSent || Other.bHasSent;
			Order.bHasLeft = Order.bHasLeft || Other.bHasLeft;
		}
		// Only a pass that left entries of the class behind can have sent one of them ahead of its turn.
		if (not Order.bHasSent || not Order.bHasLeft)
		{
			continue;
		}
		const bool bIsWatched = ClassIndex == 1;
		(bIsWatched ? First.M_WatchedWaits : First.M_UnseenWaits)
			.NotePassOrder(Order.YoungestSentWaitSeconds, Order.OldestLeftWaitSeconds);
		if (Second != nullptr)
		{
			(bIsWatched ? Second->M_WatchedWaits : Second->M_UnseenWaits)
				.NotePassOrder(Order.YoungestSentWaitSeconds, Order.OldestLeftWaitSeconds);
		}
	}
}

void FRTSNetMoveSender::RunPassesTogether(FRTSNetMoveSender& First, FRTSNetMoveSender& Second, const double NowSeconds,
                                          const bool bFirstGoesOnTie, IRTSNetMoveBatchSink& Sink,
                                          const TFunctionRef<void(bool bIsSecond)> SelectSender)
{
	// One line, one grace: from the longer watched wait of the two in the pass before.
	const double UnseenGraceSeconds = FRTSNetMoveScheduleRule::GetUnseenGraceSeconds(
		FMath::Max(First.M_PassWatchedWaitSeconds, Second.M_PassWatchedWaitSeconds));
	First.M_UnseenGraceSeconds = UnseenGraceSeconds;
	Second.M_UnseenGraceSeconds = UnseenGraceSeconds;
	First.PreparePass(NowSeconds);
	Second.PreparePass(NowSeconds);
	while (First.GetHasEntriesToSend() || Second.GetHasEntriesToSend())
	{
		bool bSecondGoes = not First.GetHasEntriesToSend();
		if (First.GetHasEntriesToSend() && Second.GetHasEntriesToSend())
		{
			const double FirstKey = First.GetNextOrderKeySeconds();
			const double SecondKey = Second.GetNextOrderKeySeconds();
			bSecondGoes = SecondKey < FirstKey || (SecondKey == FirstKey && not bFirstGoesOnTie);
		}
		SelectSender(bSecondGoes);
		FRTSNetMoveSender& Sender = bSecondGoes ? Second : First;
		const FRTSNetMoveSender& Other = bSecondGoes ? First : Second;
		const double MaxOrderKeySeconds = Other.GetHasEntriesToSend()
			                                  ? Other.GetNextOrderKeySeconds() + FRTSNetMoveScheduleRule::MaxJumpAheadSeconds
			                                  : TNumericLimits<double>::Max();
		// One batch that is refused ends the pass of both: what the other sender has left waits less long, and
		// a smaller batch of it slipping through would be served ahead of its turn.
		if (Sender.SendNextBatch(NowSeconds, Sink, MaxOrderKeySeconds) == ERTSNetMovePassStep::Refused)
		{
			break;
		}
	}
	First.FinishPass(NowSeconds);
	Second.FinishPass(NowSeconds);
	NotePassOrders(First, &Second);
}

bool FRTSNetMoveSender::ResumeWait(FUnitRow& Row, const double NowSeconds)
{
	constexpr double MaxPauseSeconds = 1.0;
	const double Pause = NowSeconds - Row.WaitPausedAtSeconds.Get(NowSeconds);
	const bool bResume = Row.bIsWaiting || (Row.WaitPausedAtSeconds.IsSet() && Pause >= 0.0 && Pause <= MaxPauseSeconds);
	Row.WaitPausedAtSeconds.Reset();
	Row.bIsWaiting = true;
	// The clock went back (a new time base): nobody waits from the future.
	Row.WaitingSinceSeconds = bResume ? FMath::Min(Row.WaitingSinceSeconds, NowSeconds) : NowSeconds;
	return Row.WaitingSinceSeconds < NowSeconds;
}

bool FRTSNetMoveSender::StageCandidate(const int32 RowIndex, const FRTSKeyframeSendDecision& Decision)
{
	FUnitRow& Row = M_Rows[RowIndex];
	FCandidate& Candidate = M_Candidates.AddDefaulted_GetRef();
	FStagedEntry& Staged = Candidate.Staged;
	Staged.RowIndex = RowIndex;
	Staged.Decision = Decision;
	Staged.Decision.Prediction = FRTSKeyframeSendRules::PrepareWirePrediction(Row.Record, Decision, M_Grid);
	Staged.NumEntryBytes = FRTSNetMoveEntry::Write(Row.UnitId, Staged.Decision.Prediction, M_Grid,
	                                              M_PassStampMs, Candidate.EntryBytes);
	if (Staged.NumEntryBytes > 0)
	{
		return true;
	}
	// No wire grid, a state of another time than this pass or a prediction longer than an entry can
	// say: nothing was committed, the unit is asked again next frame.
	++M_Stats.EntriesNotWritable;
	Row.bIsWaiting = false;
	Row.WaitPausedAtSeconds.Reset();
	M_Candidates.Pop(EAllowShrinking::No);
	return false;
}

bool FRTSNetMoveSender::TryPrepareCandidate(const int32 RowIndex, const double NowSeconds)
{
	FUnitRow& Row = M_Rows[RowIndex];
	if (not GetIsDue(Row, NowSeconds))
	{
		// A unit that is not sent this frame (attached, hidden) is owed nothing while that lasts.
		if (not Row.bHasStateThisFrame)
		{
			Row.bIsWaiting = false;
			Row.WaitPausedAtSeconds.Reset();
			Row.ChassisMotion = FChassisMotion();
		}
		return false;
	}
	const FRTSKeyframeSendDecision Decision = FRTSKeyframeSendRules::Decide(Row.Record, Row.State, M_Settings, M_Grid);
	if (Decision.GetWasRefused())
	{
		++M_Stats.DecisionsRefused;
		Row.WaitPausedAtSeconds.Reset();
		Row.bIsWaiting = false;
		return false;
	}
	M_Stats.DecisionsOutsideWireBox += Decision.bIsOutsideWireBox ? 1 : 0;
	if (not Decision.GetShouldSend())
	{
		// Nothing goes out, so there is nothing the transport could refuse: the decision counts at once.
		// Only the first Nothing starts the pause. Repeated reads must not extend it.
		if (Row.bIsWaiting)
		{
			Row.WaitPausedAtSeconds = NowSeconds;
		}
		FRTSKeyframeSendRules::Commit(Row.Record, Decision, M_Grid);
		NoteDecided(Row, NowSeconds);
		Row.bIsWaiting = false;
		return false;
	}
	return StageCandidate(RowIndex, Decision);
}

void FRTSNetMoveSender::PreparePass(const double NowSeconds)
{
	M_Candidates.Reset();
	M_Order.Reset();
	M_BatchCandidates.Reset();
	M_NextCandidate = 0;
	M_Stats.UnitsLeftInLastPass = 0;
	M_PassWatchedWaitSeconds = 0.0;
	M_PassOrder[0] = FPassOrder();
	M_PassOrder[1] = FPassOrder();
	M_WatchedWaits.BeginPass(NowSeconds);
	M_UnseenWaits.BeginPass(NowSeconds);
	const int32 NumRows = M_Rows.Num();
	if (NumRows == 0)
	{
		M_PassStartRow = 0;
		return;
	}
	M_PassStartRow = M_NextStartRow % NumRows;
	// The first keyframe of an entry has no time of its own: it is this stamp.
	M_PassStampMs = FRTSKeyframeWire::PackTime(NowSeconds);
	bool bHasWaitedBefore = false;
	bool bHasWatched = false;
	bool bHasUnseen = false;
	for (int32 Step = 0; Step < NumRows; ++Step)
	{
		const int32 RowIndex = (M_PassStartRow + Step) % NumRows;
		FUnitRow& Row = M_Rows[RowIndex];
		if (not TryPrepareCandidate(RowIndex, NowSeconds))
		{
			continue;
		}
		bHasWaitedBefore |= ResumeWait(Row, NowSeconds);
		FCandidate& Candidate = M_Candidates.Last();
		Candidate.WaitingSinceSeconds = Row.WaitingSinceSeconds;
		Candidate.bIsWatched = M_WatchRule.GetIsWatched(Row.State.Position);
		Candidate.OrderKeySeconds = FRTSNetMoveScheduleRule::GetOrderKeySeconds(
			Row.WaitingSinceSeconds, Candidate.bIsWatched, M_UnseenGraceSeconds);
		if (Candidate.bIsWatched)
		{
			M_PassWatchedWaitSeconds = FMath::Max(M_PassWatchedWaitSeconds, NowSeconds - Row.WaitingSinceSeconds);
		}
		bHasWatched = bHasWatched || Candidate.bIsWatched;
		bHasUnseen = bHasUnseen || not Candidate.bIsWatched;
		M_Order.Add(M_Candidates.Num() - 1);
	}
	// In the order of the rows unless somebody waited from an earlier pass or the client sees only some of
	// them: a pass that carries everything costs no sort. The candidates stand in the order of the rows, so
	// their index breaks a tie the way the rows would.
	if (M_Order.Num() < 2 || not (bHasWaitedBefore || (bHasWatched && bHasUnseen)))
	{
		return;
	}
	++M_Stats.PassesOrdered;
	const TArray<FCandidate>& Candidates = M_Candidates;
	M_Order.Sort([&Candidates](const int32 Left, const int32 Right)
	{
		const double LeftKey = Candidates[Left].OrderKeySeconds;
		const double RightKey = Candidates[Right].OrderKeySeconds;
		return LeftKey < RightKey || (LeftKey == RightKey && Left < Right);
	});
}

double FRTSNetMoveSender::GetNextOrderKeySeconds() const
{
	return M_Order.IsValidIndex(M_NextCandidate) ? M_Candidates[M_Order[M_NextCandidate]].OrderKeySeconds : 0.0;
}

ERTSNetMovePassStep FRTSNetMoveSender::SendNextBatch(const double NowSeconds, IRTSNetMoveBatchSink& Sink,
                                                     const double MaxOrderKeySeconds)
{
	M_BatchCandidates.Reset();
	if (M_NextCandidate >= M_Order.Num())
	{
		return ERTSNetMovePassStep::Nothing;
	}
	Sink.BeginMoveBatch(M_PassStampMs);
	while (M_NextCandidate < M_Order.Num())
	{
		const int32 CandidateIndex = M_Order[M_NextCandidate];
		const FCandidate& Candidate = M_Candidates[CandidateIndex];
		if (M_BatchCandidates.Num() > 0 && Candidate.OrderKeySeconds > MaxOrderKeySeconds)
		{
			// What follows waits too much shorter than the other sender's next entry: that one goes first.
			break;
		}
		if (Sink.TryAppendMoveEntry(Candidate.EntryBytes, Candidate.Staged.NumEntryBytes))
		{
			M_BatchCandidates.Add(CandidateIndex);
			++M_NextCandidate;
			continue;
		}
		if (M_BatchCandidates.Num() > 0)
		{
			// The batch is full: it goes out and this entry opens the next one.
			break;
		}
		// An entry that does not fit an empty batch can never be sent.
		++M_Stats.EntriesNotWritable;
		M_Rows[Candidate.Staged.RowIndex].bIsWaiting = false;
		++M_NextCandidate;
	}
	if (M_BatchCandidates.Num() == 0)
	{
		return ERTSNetMovePassStep::Nothing;
	}
	uint16 BatchNumber = 0;
	if (not Sink.TrySendMoveBatch(BatchNumber))
	{
		// Nothing was sent, so nothing is committed: the entries of this batch are still to send.
		M_NextCandidate -= M_BatchCandidates.Num();
		++M_Stats.PassesCutShort;
		M_Stats.EntriesNotSent += M_BatchCandidates.Num();
		M_BatchCandidates.Reset();
		return ERTSNetMovePassStep::Refused;
	}
	CommitSentBatch(M_BatchCandidates, BatchNumber, NowSeconds);
	M_BatchCandidates.Reset();
	return ERTSNetMovePassStep::Sent;
}

void FRTSNetMoveSender::CommitSentBatch(const TConstArrayView<int32> CandidateIndices, const uint16 BatchNumber,
                                        const double NowSeconds)
{
	FSentBatch& SentBatch = M_SentBatches[BatchNumber % NumRememberedBatches];
	SentBatch.BatchNumber = BatchNumber;
	SentBatch.bIsHeld = true;
	SentBatch.Entries.Reset();
	for (const int32 CandidateIndex : CandidateIndices)
	{
		const FCandidate& Candidate = M_Candidates[CandidateIndex];
		const FStagedEntry& Staged = Candidate.Staged;
		FUnitRow& Row = M_Rows[Staged.RowIndex];
		const FRTSMovePrediction& Prediction = Staged.Decision.Prediction;
		FRTSKeyframeSendRules::CommitPrepared(Row.Record, Staged.Decision, Prediction);
		Row.Resends += Staged.Decision.Reason == ERTSKeyframeSendReason::ResendUnacked ? 1u : 0u;
		Row.bIsWaiting = false;
		NoteDecided(Row, NowSeconds);
		FSentEntry& SentEntry = SentBatch.Entries.AddDefaulted_GetRef();
		SentEntry.UnitId = Row.UnitId;
		SentEntry.RowSerial = Row.Serial;
		SentEntry.Sequence = Prediction.Sequence;
		SentEntry.Epoch = Prediction.Epoch;
		CountSent(Staged);
		FRTSNetWaitWindow& Waits = Candidate.bIsWatched ? M_WatchedWaits : M_UnseenWaits;
		const double WaitSeconds = NowSeconds - Candidate.WaitingSinceSeconds;
		Waits.NoteSent(WaitSeconds, bM_LastPassWasShort);
		FPassOrder& Order = M_PassOrder[Candidate.bIsWatched ? 1 : 0];
		Order.YoungestSentWaitSeconds = Order.bHasSent ? FMath::Min(Order.YoungestSentWaitSeconds, WaitSeconds) : WaitSeconds;
		Order.bHasSent = true;
		M_Stats.EntriesSentWatched += Candidate.bIsWatched ? 1 : 0;
		M_Stats.EntriesSentUnseen += Candidate.bIsWatched ? 0 : 1;
	}
	++M_Stats.BatchesSent;
}

void FRTSNetMoveSender::FinishPass(const double NowSeconds)
{
	const int32 NumLeft = M_Order.Num() - M_NextCandidate;
	M_Stats.UnitsLeftInLastPass = FMath::Max(NumLeft, 0);
	if (NumLeft <= 0)
	{
		bM_LastPassWasShort = false;
		// Everybody was served: the next pass may start where this one did.
		M_NextStartRow = M_PassStartRow;
		return;
	}
	bM_LastPassWasShort = true;
	++M_Stats.PassesShort;
	M_Stats.EntriesDeferred += NumLeft;
	// The first unit that was not served leads the rows of the next pass: among units that wait equally
	// long the rows break the tie, and it must not be broken the same way twice.
	M_NextStartRow = M_Candidates[M_Order[M_NextCandidate]].Staged.RowIndex;
	for (int32 OrderIndex = M_NextCandidate; OrderIndex < M_Order.Num(); ++OrderIndex)
	{
		const FCandidate& Candidate = M_Candidates[M_Order[OrderIndex]];
		FRTSNetWaitWindow& Waits = Candidate.bIsWatched ? M_WatchedWaits : M_UnseenWaits;
		const double OwedSeconds = NowSeconds - Candidate.WaitingSinceSeconds;
		Waits.NoteUnsent(OwedSeconds);
		FPassOrder& Order = M_PassOrder[Candidate.bIsWatched ? 1 : 0];
		Order.OldestLeftWaitSeconds = Order.bHasLeft ? FMath::Max(Order.OldestLeftWaitSeconds, OwedSeconds) : OwedSeconds;
		Order.bHasLeft = true;
	}
}
