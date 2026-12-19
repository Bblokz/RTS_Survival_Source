#pragma once

#include "CoreMinimal.h"

enum class ECoopFilmPhase : uint8
{
	Idle, Scheduled, Playing, Ending, Finished
};

enum class ECoopFilmEnd : uint8
{
	Natural, Skipped, SubjectLost, Result
};

struct FCoopFilmRequest
{
	uint8 Cue = 0;
	uint64 Cause = 0;
	int64 Earliest = 0;
	uint64 Subject = 0;
};

struct FCoopFilmState
{
	uint32 Instance = 0;
	uint64 Subject = 0;
	int64 Start = 0;
	int64 End = 0;
	int64 Skip = 0;
	uint8 Cue = 0;
	uint8 Votes = 0;
	ECoopFilmPhase Phase = ECoopFilmPhase::Idle;
	ECoopFilmEnd Reason = ECoopFilmEnd::Natural;
	int64 Until() const;
	bool Active(int64 Stamp) const;
	bool Valid() const;
};

struct FCoopFilmClock
{
	int64 Now = 0;
	double Rate = 1;
	uint32 Generation = 0;
	uint32 Round = 0;
	bool bFrozen = false;
	bool bGuestConnected = false;
};

struct FCoopFilmVote
{
	uint32 Instance = 0;
	uint32 Generation = 0;
	uint32 Round = 0;
	bool bCompleted = false;
};

/** @brief Feed one durable director from S1, including the final step before an S7 cut. */
class FCoopFilmDirector
{
public:
	static constexpr uint8 Opening = 1;
	static constexpr uint8 Reichstag = 2;
	static constexpr uint8 Sturmovik = 3;
	static constexpr uint8 Both = 3;
	static constexpr int64 Lead = 500;
	static constexpr int64 Hold = 1000;
	TFunction<void(FCoopFilmState)> FilmChanged;
	TFunction<void(uint32, ECoopFilmEnd)> Finished;
	TFunction<int64(uint8)> Duration;
	bool RequestFilm(FCoopFilmRequest Request);
	void Step(FCoopFilmClock Clock);
	bool Vote(uint8 Endpoint, FCoopFilmVote Vote);
	void SubjectLost(uint64 Subject);
	void Cancel();
	int64 RunwayFree() const;
	bool BlocksOrders() const;
	const FCoopFilmState& State() const { return M_State; }

private:
	FCoopFilmClock M_Clock;
	FCoopFilmState M_State;
	TArray<FCoopFilmRequest> M_Waiting;
	uint64 M_Causes[4] = {};
	double M_PossibleHold = 0;
	bool bM_Stopped = false;
	bool bM_Busy = false;
	bool Outstanding() const;
	void Schedule();
	void Publish() const;
	void Finish(ECoopFilmEnd Reason);
	void Commit(ECoopFilmEnd Reason);
};
