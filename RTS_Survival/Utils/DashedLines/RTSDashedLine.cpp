// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSDashedLine.h"

#include "Components/LineBatchComponent.h"

FBatchedLine RTSDashedLine::MakeLine(const FVector& Start, const FVector& End, const FRTSDashPattern& Pattern)
{
	// A life time of zero keeps the line until the batch is flushed.
	constexpr float LifeTimeUntilFlushed = 0.f;
	return FBatchedLine(Start, End, Pattern.Color, LifeTimeUntilFlushed, Pattern.Thickness, SDPG_World);
}

void RTSDashedLine::AddSegment(const FVector& SegmentStart, const FVector& SegmentEnd, const FRTSDashPattern& Pattern,
                               float& InOutPatternPosition, TArray<FBatchedLine>& OutLines)
{
	const float SegmentLength = FVector::Dist(SegmentStart, SegmentEnd);
	if (SegmentLength <= KINDA_SMALL_NUMBER || Pattern.DashLength <= 0.f)
	{
		return;
	}
	const FVector Direction = (SegmentEnd - SegmentStart) / SegmentLength;
	const float PatternLength = Pattern.DashLength + Pattern.DashGap;
	float Covered = 0.f;
	while (Covered < SegmentLength)
	{
		const bool bInDash = InOutPatternPosition < Pattern.DashLength;
		const float LeftInPhase = (bInDash ? Pattern.DashLength : PatternLength) - InOutPatternPosition;
		const float Step = FMath::Min(LeftInPhase, SegmentLength - Covered);
		if (bInDash)
		{
			OutLines.Add(MakeLine(SegmentStart + Direction * Covered, SegmentStart + Direction * (Covered + Step),
			                      Pattern));
		}
		Covered += Step;
		InOutPatternPosition = FMath::Fmod(InOutPatternPosition + Step, PatternLength);
	}
}
