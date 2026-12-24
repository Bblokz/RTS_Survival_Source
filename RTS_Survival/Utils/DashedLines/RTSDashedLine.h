// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FBatchedLine;

/** How a dashed line drawn through a line batcher looks; sizes in cm. */
struct FRTSDashPattern
{
	float DashLength = 45.f;
	float DashGap = 35.f;
	float Thickness = 5.f;
	FLinearColor Color = FLinearColor::White;
};

/** Builds dashed lines for a ULineBatchComponent, which also draws in Shipping (the DrawDebug functions do not). */
namespace RTSDashedLine
{
	/** @return One solid line that stays until its batch is flushed. */
	FBatchedLine MakeLine(const FVector& Start, const FVector& End, const FRTSDashPattern& Pattern);

	/**
	 * @brief Lays dashes along one straight piece of a line.
	 * @param SegmentStart Start of the piece.
	 * @param SegmentEnd End of the piece.
	 * @param Pattern Look of the dashes.
	 * @param InOutPatternPosition Distance into the dash-and-gap pattern; carried on to the next piece, so the dashes
	 * keep their rhythm around corners.
	 * @param OutLines Receives the dashes.
	 */
	void AddSegment(const FVector& SegmentStart, const FVector& SegmentEnd, const FRTSDashPattern& Pattern,
	                float& InOutPatternPosition, TArray<FBatchedLine>& OutLines);
}
