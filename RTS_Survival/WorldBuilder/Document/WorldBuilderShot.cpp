// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderShot.h"

namespace WorldBuilderShotsPrivate
{
	constexpr float Half = 0.5f;

	/** The curve of the match's camera tour. */
	float Ease(const float Alpha)
	{
		return Half - Half * FMath::Cos(PI * FMath::Clamp(Alpha, 0.f, 1.f));
	}
}

FWorldBuilderView FWorldBuilderView::GetClamped() const
{
	using namespace WorldBuilderShotLimits;
	FWorldBuilderView View = *this;
	View.Yaw = FRotator::NormalizeAxis(Yaw);
	View.Pitch = FMath::Clamp(Pitch, MinPitch, MaxPitch);
	View.DistanceCm = FMath::Clamp(DistanceCm, MinDistanceCm, MaxDistanceCm);
	return View;
}

bool FWorldBuilderShot::operator==(const FWorldBuilderShot& Other) const
{
	// The engine compares strings without looking at capitals.
	return From == Other.From && To == Other.To && Seconds == Other.Seconds && Flight == Other.Flight
		&& BlendSeconds == Other.BlendSeconds && WayStart == Other.WayStart && WayEnd == Other.WayEnd
		&& Caption.Equals(Other.Caption, ESearchCase::CaseSensitive);
}

FWorldBuilderView WorldBuilderShots::Blend(const FWorldBuilderView& From, const FWorldBuilderView& To, const float Alpha)
{
	FWorldBuilderView View;
	View.Focus = FMath::Lerp(From.Focus, To.Focus, static_cast<double>(Alpha));
	View.Yaw = From.Yaw + FMath::FindDeltaAngleDegrees(From.Yaw, To.Yaw) * Alpha;
	View.Pitch = FMath::Lerp(From.Pitch, To.Pitch, Alpha);
	View.DistanceCm = FMath::Lerp(From.DistanceCm, To.DistanceCm, Alpha);
	return View;
}

FWorldBuilderView WorldBuilderShots::GetOwnView(const FWorldBuilderShot& Shot, const float Seconds)
{
	const float Passed = FMath::IsNaN(Seconds) ? 0.f : Seconds;
	const float Share = Shot.Seconds > 0.f ? FMath::Clamp(Passed / Shot.Seconds, 0.f, 1.f) : 1.f;
	const float Way = FMath::LerpStable(Shot.WayStart, Shot.WayEnd, Share);
	if (Way <= 0.f)
	{
		return Shot.From;
	}
	if (Way >= 1.f)
	{
		return Shot.To;
	}
	return Blend(Shot.From, Shot.To, WorldBuilderShotsPrivate::Ease(Way));
}

float WorldBuilderShots::GetTotalSeconds(const TArray<FWorldBuilderShot>& Shots)
{
	float Total = 0.f;
	for (const FWorldBuilderShot& Shot : Shots)
	{
		Total += Shot.Seconds;
	}
	return Total;
}

TArray<FWorldBuilderShot> WorldBuilderShots::ListFlight(const TArray<FWorldBuilderShot>& Shots, const int32 Flight)
{
	return Shots.FilterByPredicate([Flight](const FWorldBuilderShot& Shot) { return Shot.Flight == Flight; });
}

int32 WorldBuilderShots::GetNumberInFilm(const TArray<FWorldBuilderShot>& Shots, const int32 Index)
{
	int32 Number = 0;
	for (int32 Earlier = 0; Earlier <= Index; ++Earlier)
	{
		Number += Shots[Earlier].Flight == Shots[Index].Flight ? 1 : 0;
	}
	return Number;
}

int32 WorldBuilderShots::FindShotAt(const TArray<FWorldBuilderShot>& Shots, const float Seconds)
{
	float End = 0.f;
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		End += Shots[Index].Seconds;
		if (Seconds < End)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FWorldBuilderView WorldBuilderShots::GetViewAt(const TArray<FWorldBuilderShot>& Shots, const FWorldBuilderView& Before,
                                               const float Seconds)
{
	using namespace WorldBuilderShotsPrivate;
	const float Time = FMath::IsNaN(Seconds) ? 0.f : Seconds;
	const int32 Index = FindShotAt(Shots, Time);
	if (Index == INDEX_NONE)
	{
		return Shots.IsEmpty() ? Before : GetOwnView(Shots.Last(), Shots.Last().Seconds);
	}
	float Start = 0.f;
	for (int32 Earlier = 0; Earlier < Index; ++Earlier)
	{
		Start += Shots[Earlier].Seconds;
	}
	const FWorldBuilderShot& Shot = Shots[Index];
	const float Passed = FMath::Max(Time - Start, 0.f);
	const FWorldBuilderView Now = GetOwnView(Shot, Passed);
	const float BlendSeconds = FMath::Min(Shot.BlendSeconds, Shot.Seconds);
	if (BlendSeconds <= 0.f || Passed >= BlendSeconds)
	{
		return Now;
	}
	const FWorldBuilderView Last = Index > 0 ? GetOwnView(Shots[Index - 1], Shots[Index - 1].Seconds) : Before;
	return Blend(Last, Now, Ease(Passed / BlendSeconds));
}
