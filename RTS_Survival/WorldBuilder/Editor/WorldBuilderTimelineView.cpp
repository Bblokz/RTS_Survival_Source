// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTimelineView.h"

namespace WorldBuilderTimelineViewPrivate
{
	constexpr float MinWidth = 1.f;
	constexpr float ShowAllScale = 1.1f;
	constexpr float RevealMargin = 0.1f;
	constexpr float RulerSteps[] = {0.1f, 0.2f, 0.5f, 1.f, 2.f, 5.f, 10.f, 15.f, 30.f, 60.f, 120.f, 300.f};
	constexpr int32 DefaultRulerParts = 5;
	constexpr int32 QuarterMinuteParts = 4;
	constexpr int32 FifteenAndThirtyParts = 3;
	constexpr float FifteenSeconds = 15.f;
	constexpr float ThirtySeconds = 30.f;
	constexpr int32 SecondsPerMinute = 60;
	constexpr int32 TenthsPerSecond = 10;
	constexpr double MaxClockSeconds = MAX_int32;

	float GetFiniteFloat(const double Value)
	{
		return static_cast<float>(FMath::Clamp(Value, -static_cast<double>(MAX_flt), static_cast<double>(MAX_flt)));
	}
}

void FWorldBuilderTimelineView::SetWidth(const float Pixels)
{
	if (FMath::IsFinite(Pixels))
	{
		M_Width = FMath::Max(Pixels, WorldBuilderTimelineViewPrivate::MinWidth);
	}
}

float FWorldBuilderTimelineView::ToPixels(const float Seconds) const
{
	if (not FMath::IsFinite(Seconds))
	{
		return 0.f;
	}
	const double Offset = static_cast<double>(Seconds) - M_Start;
	return WorldBuilderTimelineViewPrivate::GetFiniteFloat(Offset / M_SecondsWide * M_Width);
}

float FWorldBuilderTimelineView::ToSeconds(const float Pixels) const
{
	return WorldBuilderTimelineViewPrivate::GetFiniteFloat(static_cast<double>(M_Start) + GetSecondsFor(Pixels));
}

float FWorldBuilderTimelineView::GetSecondsFor(const float Pixels) const
{
	if (not FMath::IsFinite(Pixels))
	{
		return 0.f;
	}
	const double Seconds = static_cast<double>(Pixels) / M_Width * M_SecondsWide;
	return WorldBuilderTimelineViewPrivate::GetFiniteFloat(Seconds);
}

void FWorldBuilderTimelineView::SetStart(const float Seconds)
{
	if (FMath::IsFinite(Seconds))
	{
		M_Start = FMath::Max(Seconds, 0.f);
	}
}

void FWorldBuilderTimelineView::Zoom(const float Factor, const float AnchorSeconds)
{
	if (not FMath::IsFinite(Factor) || Factor <= 0.f || not FMath::IsFinite(AnchorSeconds))
	{
		return;
	}
	const double Width = static_cast<double>(M_SecondsWide) / Factor;
	const float NewWidth = static_cast<float>(FMath::Clamp(Width, static_cast<double>(MinSecondsWide), static_cast<double>(MaxSecondsWide)));
	if (NewWidth == M_SecondsWide)
	{
		return;
	}
	const double Start = FMath::Lerp(static_cast<double>(AnchorSeconds), static_cast<double>(M_Start), NewWidth / M_SecondsWide);
	SetStart(WorldBuilderTimelineViewPrivate::GetFiniteFloat(Start));
	M_SecondsWide = NewWidth;
}

void FWorldBuilderTimelineView::SetZoomShare(const float Share, const float AnchorSeconds)
{
	if (not FMath::IsFinite(Share))
	{
		return;
	}
	const float Width = MaxSecondsWide * FMath::Pow(MinSecondsWide / MaxSecondsWide, FMath::Clamp(Share, 0.f, 1.f));
	Zoom(M_SecondsWide / Width, AnchorSeconds);
}

float FWorldBuilderTimelineView::GetZoomShare() const
{
	return FMath::Loge(MaxSecondsWide / M_SecondsWide) / FMath::Loge(MaxSecondsWide / MinSecondsWide);
}

void FWorldBuilderTimelineView::ShowAll(const float FilmSeconds)
{
	if (not FMath::IsFinite(FilmSeconds))
	{
		return;
	}
	M_Start = 0.f;
	M_SecondsWide = FMath::Clamp(FilmSeconds * WorldBuilderTimelineViewPrivate::ShowAllScale, MinSecondsWide, MaxSecondsWide);
}

void FWorldBuilderTimelineView::Reveal(const float Seconds)
{
	if (not FMath::IsFinite(Seconds))
	{
		return;
	}
	const float Margin = M_SecondsWide * WorldBuilderTimelineViewPrivate::RevealMargin;
	const float Left = M_Start + Margin;
	const float Right = GetEnd() - Margin;
	SetStart(M_Start + (Seconds - FMath::Clamp(Seconds, Left, Right)));
}

float FWorldBuilderTimelineView::GetRulerStep(const float MinPixels) const
{
	using namespace WorldBuilderTimelineViewPrivate;
	const float MinSeconds = GetSecondsFor(MinPixels);
	for (const float Step : RulerSteps)
	{
		if (Step >= MinSeconds)
		{
			return Step;
		}
	}
	return RulerSteps[UE_ARRAY_COUNT(RulerSteps) - 1];
}

int32 FWorldBuilderTimelineView::GetRulerParts(const float Step)
{
	using namespace WorldBuilderTimelineViewPrivate;
	if (Step >= SecondsPerMinute)
	{
		return QuarterMinuteParts;
	}
	return Step == FifteenSeconds || Step == ThirtySeconds ? FifteenAndThirtyParts : DefaultRulerParts;
}

FString FWorldBuilderTimelineView::GetTimeText(const float Seconds, const bool bWithTenths)
{
	using namespace WorldBuilderTimelineViewPrivate;
	const double Bounded = FMath::IsFinite(Seconds) ? FMath::Clamp(static_cast<double>(Seconds), 0.0, MaxClockSeconds) : 0.0;
	const int32 Scale = bWithTenths ? TenthsPerSecond : 1;
	const int64 Ticks = FMath::RoundToInt64(Bounded * Scale);
	const int32 Minutes = static_cast<int32>(Ticks / (Scale * SecondsPerMinute));
	const int32 WithinMinute = static_cast<int32>(Ticks / Scale % SecondsPerMinute);
	const int32 Fraction = static_cast<int32>(Ticks % Scale);
	return bWithTenths ? FString::Printf(TEXT("%d:%02d.%d"), Minutes, WithinMinute, Fraction)
		: FString::Printf(TEXT("%d:%02d"), Minutes, WithinMinute);
}
