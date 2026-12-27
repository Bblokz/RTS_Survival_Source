// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmCues.h"

#include <cmath>

namespace WorldBuilderFilmCuesPrivate
{
	constexpr float BeforeFirstFrame = -1.f;

	TArray<int32> TakeSounding(TSet<int32>& Sounding)
	{
		TArray<int32> Stops = Sounding.Array();
		Stops.Sort();
		Sounding.Reset();
		return Stops;
	}

	bool IsInFilm(const FWorldBuilderFilmClip& Clip, const float FilmSeconds)
	{
		return FMath::IsFinite(Clip.Start) && FMath::IsFinite(Clip.GetEnd())
			&& Clip.Start >= 0.f && Clip.Start < FilmSeconds && Clip.GetEnd() > Clip.Start;
	}

	bool IsOneShot(const FWorldBuilderFilmClip& Clip)
	{
		return Clip.Track == EWorldBuilderFilmTrack::World
			&& (Clip.Effect == EWorldBuilderFilmEffect::Explosion || Clip.Effect == EWorldBuilderFilmEffect::Fire
				|| Clip.Effect == EWorldBuilderFilmEffect::Shake);
	}
}

void FWorldBuilderFilmCues::Begin(TArray<FWorldBuilderFilmClip> Clips, const float FilmSeconds)
{
	M_Clips = MoveTemp(Clips);
	M_FilmSeconds = FMath::IsFinite(FilmSeconds) ? FMath::Max(0.f, FilmSeconds) : 0.f;
	M_LastSeconds = WorldBuilderFilmCuesPrivate::BeforeFirstFrame;
	M_Sounding.Reset();
}

FWorldBuilderFilmStep FWorldBuilderFilmCues::Advance(const float Seconds, const bool bIsPlaying)
{
	using namespace WorldBuilderFilmCuesPrivate;
	FWorldBuilderFilmStep Step;
	if (not bIsPlaying || not FMath::IsFinite(Seconds) || Seconds < 0.f)
	{
		Step.Stops = TakeSounding(M_Sounding);
		// Stopped at the very moment that has just been played: what began then has happened already.
		if (M_LastSeconds.IsSet() && M_LastSeconds.GetValue() == Seconds)
		{
			return Step;
		}
		// What begins at the very moment that is shown now happens once the film goes on from here.
		M_LastSeconds.Reset();
		if (FMath::IsFinite(Seconds))
		{
			M_LastSeconds = Seconds > 0.f ? std::nextafter(Seconds, BeforeFirstFrame) : BeforeFirstFrame;
		}
		return Step;
	}

	const float LastSeconds = M_LastSeconds.Get(Seconds);
	const bool bJumped = Seconds < LastSeconds || Seconds - FMath::Max(0.f, LastSeconds) > JumpSeconds;
	const bool bCrossedEffects = M_LastSeconds.IsSet() && not bJumped && Seconds < M_FilmSeconds;
	M_LastSeconds = Seconds;

	for (int32 Index = 0; Index < M_Clips.Num(); ++Index)
	{
		const FWorldBuilderFilmClip& Clip = M_Clips[Index];
		if (not IsInFilm(Clip, M_FilmSeconds))
		{
			continue;
		}
		// After a slow picture a fire can already be over; the others are over at once and always happen.
		const bool bIsOver = Clip.Effect == EWorldBuilderFilmEffect::Fire && Clip.GetEnd() <= Seconds;
		if (bCrossedEffects && IsOneShot(Clip) && not bIsOver && LastSeconds < Clip.Start && Clip.Start <= Seconds)
		{
			Step.Effects.Add(Index);
		}
		const bool bWasSounding = M_Sounding.Contains(Index);
		const bool bShouldSound = Clip.GetIsHeard() && Seconds >= Clip.Start && Seconds < FMath::Min(Clip.GetEnd(), M_FilmSeconds);
		if (bWasSounding && (not bShouldSound || bJumped))
		{
			Step.Stops.Add(Index);
			M_Sounding.Remove(Index);
		}
		if (bShouldSound && (not bWasSounding || bJumped))
		{
			const float Offset = FMath::IsFinite(Clip.SoundOffset) ? FMath::Max(0.f, Clip.SoundOffset) : 0.f;
			Step.Starts.Add({Index, Offset + (Seconds - Clip.Start)});
			M_Sounding.Add(Index);
		}
	}
	Step.Effects.StableSort([this](const int32 Left, const int32 Right)
	{
		return M_Clips[Left].Start < M_Clips[Right].Start;
	});
	return Step;
}

TArray<int32> FWorldBuilderFilmCues::End()
{
	M_Clips.Reset();
	M_FilmSeconds = 0.f;
	M_LastSeconds.Reset();
	return WorldBuilderFilmCuesPrivate::TakeSounding(M_Sounding);
}
