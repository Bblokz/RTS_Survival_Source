// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisFilmQueue.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"

FCoopParisFilmRow CoopParisFilmRows::MakeRow(const ECoopParisFilm Film, const uint32 Serial, const FCoopFilmState& State)
{
	FCoopParisFilmRow Row;
	Row.Film = Film;
	Row.Serial = Serial;
	Row.Phase = static_cast<uint8>(State.Phase);
	Row.Reason = static_cast<uint8>(State.Reason);
	Row.Votes = State.Votes;
	Row.Start = State.Start;
	Row.End = State.End;
	Row.Skip = State.Skip;
	return Row;
}

FCoopFilmState CoopParisFilmRows::MakeState(const FCoopParisFilmRow& Row)
{
	FCoopFilmState State;
	State.Instance = Instance;
	State.Cue = FCoopFilmDirector::Opening;
	State.Phase = static_cast<ECoopFilmPhase>(Row.Phase);
	State.Reason = static_cast<ECoopFilmEnd>(Row.Reason);
	State.Votes = Row.Votes;
	State.Start = Row.Start;
	State.End = Row.End;
	State.Skip = Row.Skip;
	return State;
}

bool CoopParisFilmRows::GetHoldsScreens(const FCoopParisFilmRow& Row, const int64 Now)
{
	const FCoopFilmState State = MakeState(Row);
	return Row.Film != ECoopParisFilm::None && State.Valid() && State.Phase != ECoopFilmPhase::Finished
		&& Now < State.Until();
}

bool CoopParisFilmRows::ReadVote(FRTSStartWire& Body, uint32& OutSerial)
{
	OutSerial = Body.Number();
	const bool bIsCompleted = Body.Read(1) == 1;
	return OutSerial != 0 && bIsCompleted && Body.Complete();
}

void FCoopParisFilmQueue::Request(const ECoopParisFilm Film)
{
	if (Film == ECoopParisFilm::None || M_Requested.Contains(Film))
	{
		return;
	}
	M_Requested.Add(Film);
	if (FindLength(Film) <= 0)
	{
		NoteStart(Film, M_Now);
		M_Finished.Add(Film);
		return;
	}
	M_Waiting.Add(Film);
}

void FCoopParisFilmQueue::Step(const FCoopFilmClock& Clock)
{
	M_Now = FMath::Max(M_Now, Clock.Now);
	if (not GetIsRunning())
	{
		// Planning a film needs a running clock.
		if (M_Waiting.IsEmpty() || Clock.bFrozen || Clock.Generation == 0 || Clock.Round == 0)
		{
			return;
		}
		StartNext();
	}
	M_Director->Step(Clock);
	ReadDirector();
}

void FCoopParisFilmQueue::StartNext()
{
	const ECoopParisFilm Film = M_Waiting[0];
	M_Waiting.RemoveAt(0);
	M_Director = MakeUnique<FCoopFilmDirector>();
	M_Director->Duration = [LengthMs = FindLength(Film)](uint8) { return LengthMs; };
	FCoopFilmRequest FilmRequest;
	FilmRequest.Cue = FCoopFilmDirector::Opening;
	FilmRequest.Cause = 1;
	M_Director->RequestFilm(FilmRequest);
	const uint32 Serial = M_Row.Serial + 1;
	M_Row = FCoopParisFilmRow();
	M_Row.Film = Film;
	M_Row.Serial = Serial;
}

void FCoopParisFilmQueue::ReadDirector()
{
	const FCoopFilmState& State = M_Director->State();
	if (State.Phase == ECoopFilmPhase::Idle)
	{
		return;
	}
	M_Row = CoopParisFilmRows::MakeRow(M_Row.Film, M_Row.Serial, State);
	if (State.Phase != ECoopFilmPhase::Scheduled)
	{
		NoteStart(M_Row.Film, State.Start);
	}
	if (State.Phase == ECoopFilmPhase::Finished)
	{
		M_Finished.Add(M_Row.Film);
		M_Director.Reset();
	}
}

void FCoopParisFilmQueue::NoteStart(const ECoopParisFilm Film, const int64 At)
{
	if (not M_StartedAt.Contains(Film))
	{
		// Zero means that it has not started.
		M_StartedAt.Add(Film, FMath::Max<int64>(At, 1));
	}
}

void FCoopParisFilmQueue::Vote(const uint8 Player, const uint32 Serial, const uint32 Generation, const uint32 Round)
{
	if (not GetIsRunning() || Serial != M_Row.Serial)
	{
		return;
	}
	FCoopFilmVote Ballot;
	Ballot.Instance = CoopParisFilmRows::Instance;
	Ballot.Generation = Generation;
	Ballot.Round = Round;
	Ballot.bCompleted = true;
	if (M_Director->Vote(Player, Ballot))
	{
		ReadDirector();
	}
}

bool FCoopParisFilmQueue::GetIsFinished(const ECoopParisFilm Film) const
{
	return M_Finished.Contains(Film);
}

int64 FCoopParisFilmQueue::GetStartedAt(const ECoopParisFilm Film) const
{
	return M_StartedAt.FindRef(Film);
}

bool FCoopParisFilmQueue::GetIsBusy() const
{
	return GetIsRunning() || not M_Waiting.IsEmpty();
}
