// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilms.h"

#include "Engine/World.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "WorldBuilderIntro.h"
#include "WorldBuilderMatchFilm.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderFilms, Log, All);

namespace WorldBuilderFilmsPrivate
{
	constexpr double SecondsBetweenFilms = 5.0;
	constexpr double LongestWaitSeconds = 10.0;
	// A film that waits for the camera to stop begins a little later than it was asked to.
	constexpr double SpareSeconds = 10.0;
	constexpr int32 MostInARow = 4;
}

bool FWorldBuilderFilmClock::TryAsk(const double Seconds)
{
	using namespace WorldBuilderFilmsPrivate;
	const bool bHadTime = not bM_IsBusy && Seconds - M_LastEndSeconds >= SecondsBetweenFilms;
	M_InARow = bHadTime ? 0 : M_InARow;
	if (M_InARow >= MostInARow)
	{
		return false;
	}
	++M_InARow;
	M_WaitsSinceSeconds = bM_IsBusy ? M_WaitsSinceSeconds : Seconds;
	bM_IsBusy = true;
	return true;
}

bool FWorldBuilderFilmClock::GetIsTooLate(const double Seconds) const
{
	return Seconds - M_WaitsSinceSeconds > WorldBuilderFilmsPrivate::LongestWaitSeconds;
}

void FWorldBuilderFilmClock::Begin(const double Seconds, const float LengthSeconds)
{
	M_LatestEndSeconds = Seconds + LengthSeconds + WorldBuilderFilmsPrivate::SpareSeconds;
}

bool FWorldBuilderFilmClock::GetRunsTooLong(const double Seconds) const
{
	return Seconds > M_LatestEndSeconds;
}

void FWorldBuilderFilmClock::End(const double Seconds, const bool bIsLast)
{
	M_WaitsSinceSeconds = Seconds;
	M_LastEndSeconds = Seconds;
	bM_IsBusy = not bIsLast;
}

bool FWorldBuilderFilms::Ask(const UWorld& World, FWorldBuilderFilm Film)
{
	// The tour and the title run on the clock that the speed of the match does not change.
	if (not bM_MayPlay || not M_Clock.TryAsk(World.GetRealTimeSeconds()))
	{
		return false;
	}
	M_Films.Add(MoveTemp(Film));
	return true;
}

void FWorldBuilderFilms::Advance(UWorld& World, UWorldBuilderKeepHQMission* const Mission, FWorldBuilderMatchFilm& MatchFilm)
{
	if (M_Films.IsEmpty() || not IsValid(Mission))
	{
		return;
	}
	const double Now = World.GetRealTimeSeconds();
	if (bM_IsPlaying && not Mission->GetIsFilmPlaying())
	{
		UE_LOG(LogWorldBuilderFilms, Display, TEXT("RTS_CUSTOM_MISSION film %d is over"), M_Begun);
		MatchFilm.End();
		EndFirst(Now);
	}
	if (bM_IsPlaying && M_Clock.GetRunsTooLong(Now))
	{
		UE_LOG(LogWorldBuilderFilms, Warning, TEXT("RTS_CUSTOM_MISSION film %d ran too long and was ended"), M_Begun);
		Mission->StopFilm();
		MatchFilm.End();
		EndFirst(Now);
	}
	if (not bM_IsPlaying && not M_Films.IsEmpty())
	{
		TryBegin(World, *Mission, MatchFilm);
	}
}

void FWorldBuilderFilms::TryBegin(UWorld& World, UWorldBuilderKeepHQMission& Mission, FWorldBuilderMatchFilm& MatchFilm)
{
	const double Now = World.GetRealTimeSeconds();
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	if (IsValid(Controller) && Controller->GetCanStartScreenTakeover())
	{
		const float LengthSeconds = Mission.PlayFilm(M_Films[0]);
		bM_IsPlaying = LengthSeconds > 0.f;
		M_Begun += bM_IsPlaying ? 1 : 0;
		UE_LOG(LogWorldBuilderFilms, Display, TEXT("RTS_CUSTOM_MISSION film %d with %d shots begins, %.1f seconds"), M_Begun,
		       M_Films[0].Shots.Num(), LengthSeconds);
		M_Clock.Begin(Now, LengthSeconds);
		if (not bM_IsPlaying)
		{
			EndFirst(Now);
			return;
		}
		MatchFilm.Begin(World, Mission, M_Films[0]);
		return;
	}
	if (M_Clock.GetIsTooLate(Now))
	{
		UE_LOG(LogWorldBuilderFilms, Display, TEXT("RTS_CUSTOM_MISSION a film is left out: something else has the screen"));
		EndFirst(Now);
	}
}

void FWorldBuilderFilms::EndFirst(const double Seconds)
{
	bM_IsPlaying = false;
	M_Films.RemoveAt(0);
	M_Clock.End(Seconds, M_Films.IsEmpty());
}

void FWorldBuilderFilms::EndAll(UWorldBuilderKeepHQMission* const Mission)
{
	bM_MayPlay = false;
	M_Films.Reset();
	if (IsValid(Mission))
	{
		Mission->StopFilm();
	}
	bM_IsPlaying = false;
}
