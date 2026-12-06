// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSMiniMapRouteHighlightSubsystem.h"

#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSMiniMapRouteHighlightPrivate
{
	// Points closer than this (cm, XY) to the previous one add nothing to the line.
	constexpr double MinPointSpacing = 1.0;
	constexpr float MinThickness = 0.5f;
}

bool URTSMiniMapRouteHighlightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool URTSMiniMapRouteHighlightSubsystem::AddRouteHighlight(const TArray<FVector>& WorldPoints,
                                                           const float DrawSeconds, const float HoldSeconds,
                                                           const FLinearColor& Color, const float Thickness,
                                                           const float EraseSeconds)
{
	const float ClampedDrawSeconds = FMath::Max(DrawSeconds, 0.f);
	const float ClampedHoldSeconds = FMath::Max(HoldSeconds, 0.f);
	const float ClampedEraseSeconds = FMath::Max(EraseSeconds, 0.f);
	if (ClampedDrawSeconds + ClampedHoldSeconds + ClampedEraseSeconds <= 0.f)
	{
		RTSFunctionLibrary::ReportError("AddRouteHighlight needs a draw, hold or erase duration above zero.");
		return false;
	}
	FRTSMiniMapRouteHighlight NewHighlight;
	BuildRoutePolyline(WorldPoints, NewHighlight.M_WorldPoints, NewHighlight.M_DistancesAlong);
	if (NewHighlight.M_WorldPoints.Num() < 2)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("AddRouteHighlight needs at least two distinct route points (got %d points)."), WorldPoints.Num()));
		return false;
	}
	const double NowSeconds = GetRealTimeSeconds();
	RemoveExpiredHighlights(NowSeconds);
	NewHighlight.M_SpawnRealTimeSeconds = NowSeconds;
	NewHighlight.M_DrawSeconds = ClampedDrawSeconds;
	NewHighlight.M_HoldSeconds = ClampedHoldSeconds;
	NewHighlight.M_EraseSeconds = ClampedEraseSeconds;
	NewHighlight.M_Color = Color;
	NewHighlight.M_Thickness = FMath::Max(Thickness, RTSMiniMapRouteHighlightPrivate::MinThickness);
	M_Highlights.Add(MoveTemp(NewHighlight));
	return true;
}

double URTSMiniMapRouteHighlightSubsystem::GetRealTimeSeconds() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.0;
}

void URTSMiniMapRouteHighlightSubsystem::RemoveExpiredHighlights(const double NowSeconds)
{
	M_Highlights.RemoveAll([NowSeconds](const FRTSMiniMapRouteHighlight& Highlight)
	{
		if (not Highlight.GetHasStarted())
		{
			return NowSeconds - Highlight.M_SpawnRealTimeSeconds >
				RTSMiniMapRouteHighlightConstants::MaxSecondsWaitingForFirstPaint;
		}
		return NowSeconds - Highlight.M_StartRealTimeSeconds > Highlight.GetLifetimeSeconds();
	});
}

void URTSMiniMapRouteHighlightSubsystem::BuildRoutePolyline(const TArray<FVector>& WorldPoints,
                                                            TArray<FVector2D>& OutPoints,
                                                            TArray<double>& OutDistancesAlong)
{
	OutPoints.Reset(WorldPoints.Num());
	OutDistancesAlong.Reset(WorldPoints.Num());
	double DistanceAlong = 0.0;
	for (const FVector& WorldPoint : WorldPoints)
	{
		const FVector2D Point(WorldPoint);
		if (not OutPoints.IsEmpty())
		{
			const double SegmentLength = FVector2D::Distance(OutPoints.Last(), Point);
			if (SegmentLength < RTSMiniMapRouteHighlightPrivate::MinPointSpacing)
			{
				continue;
			}
			DistanceAlong += SegmentLength;
		}
		OutPoints.Add(Point);
		OutDistancesAlong.Add(DistanceAlong);
	}
}
