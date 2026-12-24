#include "CoopFilmDirector.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

int64 FCoopFilmState::Until() const
{
	return Skip ? FMath::Min(Skip, End) : End;
}

bool FCoopFilmState::Running(const int64 Stamp) const
{
	return Instance && Phase != ECoopFilmPhase::Finished && Stamp >= Start && Stamp < Until();
}

bool FCoopFilmState::Live(const int64 Stamp) const
{
	return Running(Stamp) && not Skip && Stamp >= LiveFrom && Stamp < LiveUntil;
}

bool FCoopFilmState::Active(const int64 Stamp) const
{
	return Running(Stamp) && not Live(Stamp);
}

bool FCoopFilmState::Valid() const
{
	if (not Instance || Cue < FCoopFilmDirector::Opening || Cue > FCoopFilmDirector::Sturmovik
		|| (Cue == FCoopFilmDirector::Sturmovik) != (Subject != 0) || Start < 0 || End < Start
		|| Votes > FCoopFilmDirector::Both || Phase <= ECoopFilmPhase::Idle || Phase > ECoopFilmPhase::Finished
		|| Reason > ECoopFilmEnd::Result || (Skip && (Skip < Start || Skip > End)))
	{
		return false;
	}
	const bool bWindow = LiveFrom || LiveUntil;
	if (bWindow && (LiveFrom < Start || LiveUntil <= LiveFrom || LiveUntil > End))
	{
		return false;
	}
	if (Phase == ECoopFilmPhase::Finished)
	{
		return Votes == 0;
	}
	if (Phase == ECoopFilmPhase::Ending)
	{
		return Skip && ((Reason == ECoopFilmEnd::Skipped && Votes == FCoopFilmDirector::Both)
			|| (Reason == ECoopFilmEnd::SubjectLost && Subject));
	}
	return not Skip && Reason == ECoopFilmEnd::Natural && Votes < FCoopFilmDirector::Both
		&& (not Votes || Phase == ECoopFilmPhase::Playing);
}

bool FCoopFilmDirector::Outstanding() const
{
	return M_State.Instance && M_State.Phase != ECoopFilmPhase::Finished;
}

int64 FCoopFilmDirector::Length(const uint8 Cue) const
{
	return not bSkipAll && Duration ? Duration(Cue) : 0;
}

int64 FCoopFilmDirector::LeadTime() const
{
	return bSkipAll ? 0 : FMath::CeilToInt64(Lead * M_Clock.Rate);
}

int64 FCoopFilmDirector::RunwayFree() const
{
	int64 Stamp = Outstanding() ? M_State.Until() : M_Clock.Now;
	for (const auto& Request : M_Waiting)
	{
		Stamp = FMath::Max(Stamp + LeadTime(), Request.Earliest) + Length(Request.Cue);
	}
	return Stamp;
}

bool FCoopFilmDirector::RequestFilm(const FCoopFilmRequest Request)
{
	RTS_COOP_COST(Film);
	if (bM_Stopped || not Request.Cause || Request.Cue < Opening || Request.Cue > Sturmovik
		|| Request.Earliest < 0 || Request.Earliest > MAX_uint32 || (Request.Cue == Sturmovik) != (Request.Subject != 0)
		|| not Duration || Duration(Request.Cue) <= 0)
	{
		return false;
	}
	if (M_Causes[Request.Cue])
	{
		return M_Causes[Request.Cue] == Request.Cause;
	}
	// Skipped films take no time, so they cannot hold the runway against each other.
	if (not bSkipAll && Request.Subject && (Outstanding() || M_Waiting.Num()) && Request.Earliest < RunwayFree())
	{
		return false;
	}
	M_Causes[Request.Cue] = Request.Cause;
	M_Waiting.Add(Request);
	return true;
}

void FCoopFilmDirector::Publish() const
{
	if (FilmChanged)
	{
		FilmChanged(M_State);
	}
}

void FCoopFilmDirector::Schedule()
{
	RTS_COOP_COST(Film);
	if (M_Waiting.IsEmpty())
	{
		return;
	}
	const FCoopFilmRequest Request = M_Waiting[0];
	M_Waiting.RemoveAt(0);
	const uint32 Next = M_State.Instance + 1;
	M_State = FCoopFilmState();
	M_State.Instance = Next;
	M_State.Subject = Request.Subject;
	M_State.Cue = Request.Cue;
	const int64 Target = M_Clock.Now + LeadTime();
	M_State.Start = Request.Subject ? Request.Earliest : FMath::Max(Request.Earliest, Target);
	M_State.End = M_State.Start + Length(Request.Cue);
	M_State.Phase = ECoopFilmPhase::Scheduled;
	M_PossibleHold = 0;
	NextWindow(M_State.Start);
	Publish();
}

bool FCoopFilmDirector::NextWindow(const int64 Stamp)
{
	const FCoopFilmWindow Window = Live && not bSkipAll ? Live(M_State.Cue, Stamp - M_State.Start) : FCoopFilmWindow();
	const bool bWindow = Window.Until > Window.From;
	const int64 From = bWindow ? M_State.Start + Window.From : 0;
	const int64 Until = bWindow ? M_State.Start + Window.Until : 0;
	const bool bChanged = From != M_State.LiveFrom || Until != M_State.LiveUntil;
	M_State.LiveFrom = From;
	M_State.LiveUntil = Until;
	return bChanged;
}

void FCoopFilmDirector::Step(const FCoopFilmClock Clock)
{
	RTS_COOP_COST(Film);
	if (bM_Stopped || bM_Busy || (not Clock.bFrozen && Clock.Now < M_Clock.Now) || not Clock.Generation || not Clock.Round)
	{
		return;
	}
	TGuardValue<bool> Guard(bM_Busy, true);
	const auto Previous = M_Clock;
	M_Clock = Clock;
	if (Clock.bFrozen || Clock.Rate <= 0 || not FMath::IsFinite(Clock.Rate))
	{
		M_Clock.bFrozen = true;
		return;
	}
	if (not Outstanding())
	{
		Schedule();
		return;
	}
	if (Clock.Now >= M_State.Until())
	{
		Finish(M_State.Reason);
		return;
	}
	if (not Previous.bFrozen && Previous.Rate > 0)
	{
		M_PossibleHold += FMath::Max<int64>(0, Clock.Now - FMath::Max(Previous.Now, M_State.Start)) / Previous.Rate;
	}
	if (M_State.Live(Clock.Now) || M_State.Live(Previous.Now))
	{
		// The prompt is gone during a live window, so nobody can have held it on the way into the next part.
		M_PossibleHold = 0;
	}
	bool bPublish = M_State.LiveUntil && Clock.Now >= M_State.LiveUntil && NextWindow(Clock.Now);
	if (M_State.Phase == ECoopFilmPhase::Scheduled && Clock.Now >= M_State.Start)
	{
		M_State.Phase = ECoopFilmPhase::Playing;
		bPublish = true;
	}
	if (bPublish)
	{
		Publish();
	}
}

bool FCoopFilmDirector::Vote(const uint8 Endpoint, const FCoopFilmVote Ballot)
{
	RTS_COOP_COST(Film);
	if (bM_Stopped || M_Clock.bFrozen || not Ballot.bCompleted || Endpoint < 1 || Endpoint > 2
		|| (Endpoint == 2 && not M_Clock.bGuestConnected) || Ballot.Generation != M_Clock.Generation
		|| Ballot.Round != M_Clock.Round || Ballot.Instance != M_State.Instance
		|| M_State.Phase != ECoopFilmPhase::Playing || not M_State.Active(M_Clock.Now)
		|| M_PossibleHold < Hold || (M_State.Votes & Endpoint))
	{
		return false;
	}
	M_State.Votes |= Endpoint;
	if (M_State.Votes == Both)
	{
		Commit(ECoopFilmEnd::Skipped);
		return true;
	}
	Publish();
	return true;
}

void FCoopFilmDirector::Commit(const ECoopFilmEnd Reason)
{
	M_State.Skip = FMath::Clamp(M_Clock.Now + FMath::CeilToInt64(Lead * M_Clock.Rate), M_State.Start, M_State.End);
	M_State.Reason = Reason;
	M_State.Phase = ECoopFilmPhase::Ending;
	Publish();
}

void FCoopFilmDirector::SubjectLost(const uint64 Subject)
{
	if (Subject && not M_Clock.bFrozen)
	{
		M_Waiting.RemoveAll([Subject](const FCoopFilmRequest& Pending)
		{
			return Pending.Subject == Subject;
		});
	}
	if (Subject && Subject == M_State.Subject && Outstanding() && not M_Clock.bFrozen && not M_State.Skip)
	{
		Commit(ECoopFilmEnd::SubjectLost);
	}
}

bool FCoopFilmDirector::BlocksOrders() const
{
	return M_Clock.bFrozen || bM_Stopped || M_State.Active(M_Clock.Now);
}

void FCoopFilmDirector::Finish(const ECoopFilmEnd Reason)
{
	if (not Outstanding())
	{
		return;
	}
	M_State.Phase = ECoopFilmPhase::Finished;
	M_State.Reason = Reason;
	M_State.Votes = 0;
	const uint32 Instance = M_State.Instance;
	Publish();
	if (Finished)
	{
		Finished(Instance, Reason);
	}
}

void FCoopFilmDirector::Cancel()
{
	bM_Stopped = true;
	M_Waiting.Reset();
	Finish(ECoopFilmEnd::Result);
}
