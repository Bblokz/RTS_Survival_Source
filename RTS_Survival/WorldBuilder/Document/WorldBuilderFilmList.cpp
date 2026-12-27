// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmList.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderShot.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFilmList"

bool WorldBuilderFilmList::GetCanPlay(const TArray<FWorldBuilderShot>& Shots, const int32 Number)
{
	return Number > Intro && Shots.ContainsByPredicate([Number](const FWorldBuilderShot& Shot) { return Shot.Flight == Number; });
}

FText WorldBuilderFilmList::GetName(const TArray<FWorldBuilderShot>& Shots, const int32 Number)
{
	if (Number == Intro)
	{
		return LOCTEXT("Intro", "Intro");
	}
	const FWorldBuilderShot* const First = Shots.FindByPredicate([Number](const FWorldBuilderShot& Shot)
	{
		return Shot.Flight == Number;
	});
	const FString Caption = First ? First->Caption.TrimStartAndEnd() : FString();
	return Caption.IsEmpty() ? FText::Format(LOCTEXT("Film", "Film {0}"), Number) : FText::FromString(Caption);
}

FWorldBuilderFilmInfo WorldBuilderFilmList::Get(const TArray<FWorldBuilderShot>& Shots, const int32 Number)
{
	FWorldBuilderFilmInfo Film;
	Film.Number = Number;
	Film.Name = GetName(Shots, Number);
	for (const FWorldBuilderShot& Shot : Shots)
	{
		const bool bIsOfFilm = Shot.Flight == Number;
		Film.ShotCount += bIsOfFilm ? 1 : 0;
		Film.Seconds += bIsOfFilm ? Shot.Seconds : 0.f;
	}
	return Film;
}

TArray<FWorldBuilderFilmInfo> WorldBuilderFilmList::List(const TArray<FWorldBuilderShot>& Shots)
{
	TArray<FWorldBuilderFilmInfo> Films;
	for (int32 Number = Intro + 1; Number <= WorldBuilderShotLimits::MaxFlight; ++Number)
	{
		if (GetCanPlay(Shots, Number))
		{
			Films.Add(Get(Shots, Number));
		}
	}
	return Films;
}

bool WorldBuilderFilmList::GetHasPieces(const FWorldBuilderMission& Mission, const int32 Number)
{
	const auto GetIsOfFilm = [Number](const auto& Piece) { return Piece.Film == Number; };
	return GetCanPlay(Mission.Shots, Number) || Mission.FilmClips.ContainsByPredicate(GetIsOfFilm)
		|| Mission.FilmMarkers.ContainsByPredicate(GetIsOfFilm);
}

int32 WorldBuilderFilmList::FindFree(const FWorldBuilderMission& Mission)
{
	int32 FirstEmpty = INDEX_NONE;
	for (int32 Number = Intro + 1; Number <= WorldBuilderShotLimits::MaxFlight; ++Number)
	{
		if (GetHasPieces(Mission, Number))
		{
			continue;
		}
		// A line can still name a film whose shots were deleted, and it must not play the new one.
		const bool bIsNamed = Algo::AnyOf(Mission.Triggers, [Number](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.GetNames(EWorldBuilderField::Film, Number);
		});
		if (not bIsNamed)
		{
			return Number;
		}
		FirstEmpty = FirstEmpty == INDEX_NONE ? Number : FirstEmpty;
	}
	return FirstEmpty;
}

FText WorldBuilderFilmList::GetCountText(const FWorldBuilderFilmInfo& Film)
{
	return Film.ShotCount == 0 ? LOCTEXT("NoShots", "no shots")
		                           : FText::Format(LOCTEXT("ShotCount", "{0} {0}|plural(one=shot,other=shots)"), Film.ShotCount);
}

FText WorldBuilderFilmList::GetSecondsText(const float Seconds)
{
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(1);
	return FText::Format(LOCTEXT("Seconds", "{0} s"), FText::AsNumber(Seconds, &Options));
}

FText WorldBuilderFilmList::GetSummary(const FWorldBuilderFilmInfo& Film)
{
	return Film.ShotCount == 0
		       ? FText::Format(LOCTEXT("EmptySummary", "{0} · {1}"), Film.Name, GetCountText(Film))
		       : FText::Format(LOCTEXT("Summary", "{0} · {1} · {2}"), Film.Name, GetCountText(Film), GetSecondsText(Film.Seconds));
}

#undef LOCTEXT_NAMESPACE
